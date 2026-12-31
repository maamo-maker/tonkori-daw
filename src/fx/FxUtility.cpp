#include "FxUI.h"
#include "FxProcessors.h"
#include "dsp/Filters.h"
#include "../engine/Dither.h"

/*  Redither: the last processor of a master. Reduces the word length (24, 20, 18, 16 ... bits)
    with TPDF dither and optional noise shaping; auto-black keeps digital silence silent. The same
    quantiser is used by File > Export, so a master checked here exports identically. (Pyramix
    POW-r redithering.) */

namespace tonkori::fx
{
    namespace
    {
        const int bitChoices[] { 24, 20, 18, 16, 14, 12, 8 };

        class Redither : public Processor
        {
        public:
            Redither() : Processor (info(), layout()) {}

            static Info info()
            {
                Info i { "util.redither", "Redither", "Mastering", "Pyramix POW-r redithering",
                         "Word-length reduction with TPDF dither and noise shaping; put it last" };
                i.hasInOut = false;
                i.width = 700; i.height = 330;
                return i;
            }

            static Layout layout()
            {
                Layout l;
                l.add (choiceParam ("bits", "Word length", { "24 bit", "20 bit", "18 bit", "16 bit", "14 bit", "12 bit", "8 bit" }, 3));
                l.add (choiceParam ("shape", "Dither", tonkori::dither::shapeNames(), 3));
                l.add (boolParam ("black", "Auto-black (silence stays silent)", true));
                return l;
            }

            void prepare (double, int, int ch) override
            {
                numCh = ch;
                configured = -1;
            }

            void resetState() override { q.reset(); }      // the engine's reset: the noise from its seed again (group 224)

            bool processesInDouble() const override { return true; }      // main line, 16 Dec: 64-bit
            void process (juce::AudioBuffer<float>& io, const juce::AudioBuffer<float>*) override   { run (io); }
            void process (juce::AudioBuffer<double>& io, const juce::AudioBuffer<double>*) override { run (io); }
            template<typename T> void run (juce::AudioBuffer<T>& io)
            {
                const int bits = bitChoices[juce::jlimit (0, 6, (int) raw ("bits"))];
                const int shape = (int) raw ("shape");
                const bool black = raw ("black") > 0.5f;
                const int key = bits * 100 + shape * 2 + (black ? 1 : 0);
                if (key != configured) { q.prepare (numCh, bits, (tonkori::dither::Shape) shape, black); configured = key; }
                q.process (io);
            }

            std::unique_ptr<juce::Component> createPanel() override;

        private:
            int numCh = 2, configured = -1;
            tonkori::dither::Quantiser q;
        };

        /** The shape of the requantisation noise (noise transfer function) at this sample rate. */
        class NoiseShapeView : public juce::Component, private juce::Timer
        {
        public:
            explicit NoiseShapeView (Redither& r) : proc (r) { startTimerHz (4); }

            void paint (juce::Graphics& g) override
            {
                auto r = getLocalBounds().toFloat();
                g.setColour (col::bg.darker (0.15f));
                g.fillRoundedRectangle (r, 5.0f);
                const double rate = proc.getSampleRate() > 0 ? proc.getSampleRate() : 44100.0;
                const int shape = (int) proc.raw ("shape");
                const int bits = bitChoices[juce::jlimit (0, 6, (int) proc.raw ("bits"))];
                std::vector<double> h { 1.0 };
                if (shape == 2) h = { 1.0, -1.0 };
                if (shape == 3) h = { 1.0, -1.623, 0.982, -0.109 };
                if (shape == 4) h = { 1.0, -2.412, 3.370, -3.937, 4.174, -3.353, 2.205, -1.281, 0.569, -0.0847 };
                // noise level of flat TPDF at this word length, per Hz bin over the band: total = q^2/4
                const double q = std::ldexp (1.0, -(bits - 1));
                const double flatDb = 10.0 * std::log10 (q * q / 4.0 / (rate * 0.5)) + 10.0 * std::log10 (1000.0);   // dB per kHz
                const float top = (float) flatDb + 30.0f, bottom = (float) flatDb - 40.0f;
                auto yFor = [&] (double db) { return r.getBottom() - (r.getHeight() - 20) * juce::jlimit (0.0f, 1.0f, ((float) db - bottom) / (top - bottom)) - 14; };
                auto xFor = [&] (double f) { return r.getX() + r.getWidth() * (float) (f / (rate * 0.5)); };
                g.setFont (mono (9.0f));
                for (double f = 0; f <= rate * 0.5; f += 2000.0)
                {
                    g.setColour (col::line.withAlpha (0.4f));
                    g.drawVerticalLine (juce::roundToInt (xFor (f)), r.getY(), r.getBottom() - 14);
                    if ((int) f % 4000 == 0) { g.setColour (col::textFaint); g.drawText (tonkori::numbers::upTo (f / 1000.0, 1) + "k", juce::Rectangle<float> (juce::jlimit (r.getX() + 3.0f, r.getRight() - 27.0f, xFor (f) - 12.0f), r.getBottom() - 13, 24, 11), juce::Justification::centred); }
                }
                g.setColour (col::textFaint);
                g.drawText ("flat TPDF", juce::Rectangle<float> (r.getX() + 6, yFor (flatDb) - 13, 80, 11), juce::Justification::left);
                g.setColour (col::lineStrong);
                g.drawHorizontalLine (juce::roundToInt (yFor (flatDb)), r.getX(), r.getRight());
                // hearing sensitivity region (2-5 kHz) shaded
                g.setColour (col::accent.withAlpha (0.08f));
                g.fillRect (juce::Rectangle<float>::leftTopRightBottom (xFor (2000), r.getY(), xFor (5000), r.getBottom() - 14));
                if (shape == 0) return;
                juce::Path p;
                for (int i = 0; i <= 200; ++i)
                {
                    const double f = rate * 0.5 * i / 200.0, w = 2.0 * dsp::pi * f / rate;
                    std::complex<double> s (0, 0);
                    for (size_t k = 0; k < h.size(); ++k) s += h[k] * std::polar (1.0, -w * (double) k);
                    const double db = flatDb + 20.0 * std::log10 (juce::jmax (1e-9, std::abs (s))) + (shape == 5 ? -4.77 : 0.0);
                    const auto pt = juce::Point<float> (xFor (f), yFor (db));
                    if (i == 0) p.startNewSubPath (pt); else p.lineTo (pt);
                }
                if (spectral::inSpectra())
                {
                    auto fill = p; const float foot = r.getBottom() - 14.0f;
                    fill.lineTo (r.getRight(), foot); fill.lineTo (r.getX(), foot); fill.closeSubPath();
                    g.setGradientFill (spectral::along (r.getX(), r.getRight(), [rate] (double u) { return u * rate * 0.5; }, col::bg.darker (0.15f), 0.4f)); g.fillPath (fill);
                }
                g.setColour (col::warn);
                g.strokePath (p, juce::PathStrokeType (1.8f));
                g.setColour (col::text);
                g.setFont (font (11.0f));
                g.drawText ("Requantisation noise, " + juce::String (bits) + " bit at " + juce::String (rate / 1000.0, 1) + " kHz", r.reduced (8, 6), juce::Justification::topRight);
            }

        private:
            Redither& proc;
            void timerCallback() override { repaint(); }
        };

        std::unique_ptr<juce::Component> Redither::createPanel()
        {
            struct Panel : public juce::Component
            {
                Panel (Redither& r) : view (r), bits (r, "bits"), shape (r, "shape"), black (r, "black", "Auto-black")
                {
                    for (auto* c : std::initializer_list<juce::Component*> { &view, &bits, &shape, &black, &note }) addAndMakeVisible (c);
                    note.setText ("Put it last on the master. Shaping moves the noise above 10 kHz, out of the 2-5 kHz region where hearing "
                                  "is most sensitive; use flat TPDF when the file will be processed again.", juce::dontSendNotification);
                    note.setFont (font (11.0f));
                    note.setColour (juce::Label::textColourId, col::textDim);
                    note.setJustificationType (juce::Justification::topLeft);
                }
                void resized() override
                {
                    auto r = getLocalBounds().reduced (10);
                    auto left = r.removeFromLeft (220);
                    bits.setBounds (left.removeFromTop (26)); left.removeFromTop (8);
                    shape.setBounds (left.removeFromTop (26)); left.removeFromTop (8);
                    black.setBounds (left.removeFromTop (26)); left.removeFromTop (10);
                    note.setBounds (left);
                    r.removeFromLeft (10);
                    view.setBounds (r);
                }
                NoiseShapeView view;
                Choice bits, shape;
                Toggle black;
                juce::Label note;
            };
            return std::make_unique<Panel> (*this);
        }
    }

    std::unique_ptr<Processor> makeRedither() { return std::make_unique<Redither>(); }
    Info reditherInfo() { return Redither::info(); }
}
