#pragma once
// A painter that watches every word as it is drawn (group 250): whether it is cut at the edge of its component, whether it stands
// out from what is under it, whether something is painted over it afterwards, and whether two words lie on each other.

#include <JuceHeader.h>

namespace wordwatch
{
    struct Word { juce::String text; juce::Rectangle<int> at; double contrast = 0.0; bool cut = false; juce::String how; double covered = 0.0; juce::Image after; std::vector<juce::Point<int>> ink; };

    inline double luminance (juce::Colour c)
    {
        auto f = [] (double v) { return v <= 0.03928 ? v / 12.92 : std::pow ((v + 0.055) / 1.055, 2.4); };
        return 0.2126 * f (c.getFloatRed()) + 0.7152 * f (c.getFloatGreen()) + 0.0722 * f (c.getFloatBlue());
    }
    inline double contrast (juce::Colour a, juce::Colour b) { const double x = luminance (a), y = luminance (b); return (std::max (x, y) + 0.05) / (std::min (x, y) + 0.05); }

    class Watcher : public juce::LowLevelGraphicsSoftwareRenderer
    {
    public:
        explicit Watcher (const juce::Image& im) : LowLevelGraphicsSoftwareRenderer (im), image (im) { places.push_back ({}); fills.push_back (juce::Colours::black); }

        void setOrigin (juce::Point<int> o) override { places.back() = juce::AffineTransform::translation ((float) o.x, (float) o.y).followedBy (places.back()); LowLevelGraphicsSoftwareRenderer::setOrigin (o); }
        void addTransform (const juce::AffineTransform& t) override { places.back() = t.followedBy (places.back()); LowLevelGraphicsSoftwareRenderer::addTransform (t); }
        void saveState() override { places.push_back (places.back()); fills.push_back (fills.back()); LowLevelGraphicsSoftwareRenderer::saveState(); }
        void restoreState() override { if (places.size() > 1) { places.pop_back(); fills.pop_back(); } LowLevelGraphicsSoftwareRenderer::restoreState(); }
        void setFill (const juce::FillType& f) override { fills.back() = f.isColour() ? f.colour : juce::Colours::transparentBlack; LowLevelGraphicsSoftwareRenderer::setFill (f); }
        void setOpacity (float o) override { fills.back() = fills.back().withAlpha (o); LowLevelGraphicsSoftwareRenderer::setOpacity (o); }

        void drawGlyphs (juce::Span<const uint16_t> glyphs, juce::Span<const juce::Point<float>> positions, const juce::AffineTransform& t) override
        {
            const auto font = getFont(); const auto face = font.getTypefacePtr(); Word w; juce::Rectangle<float> ink; const float h = font.getHeight() * font.getHeightToPointsFactor(), across = h * font.getHorizontalScale();
            auto& names = known[face.get()]; if (names.empty()) for (juce::juce_wchar c = 33; c < 0x2300; ++c) if (const auto g = face->getNominalGlyphForCodepoint (c); g.has_value() && *g != 0 && names.count ((int) *g) == 0) names[(int) *g] = c;
            for (size_t i = 0; i < glyphs.size(); ++i)
            {
                const auto b = face->getGlyphBounds ((int) glyphs[i]); const auto n = names.find (glyphs[i]); if (n != names.end()) w.text << juce::String::charToString (n->second); else if (w.text.isNotEmpty() && ! w.text.endsWithChar (' ')) w.text << " ";
                if (b.isEmpty()) continue; const auto one = juce::Rectangle<float> (positions[i].x + b.getX() * across, positions[i].y + b.getY() * h, b.getWidth() * across, b.getHeight() * h).transformedBy (t); ink = ink.isEmpty() ? one : ink.getUnion (one);
            }
            const auto clip = getClipBounds().toFloat(); const auto place = ink.transformedBy (places.back()); w.at = place.getSmallestIntegerContainer().getIntersection (image.getBounds());
            if (ink.isEmpty() || ! ink.intersects (clip) || w.at.isEmpty()) { LowLevelGraphicsSoftwareRenderer::drawGlyphs (glyphs, positions, t); return; }
            for (auto [by, side] : { std::pair<float, const char*> { clip.getY() - ink.getY(), "top" }, { ink.getBottom() - clip.getBottom(), "bottom" }, { clip.getX() - ink.getX(), "left" }, { ink.getRight() - clip.getRight(), "right" } })
                if (by > 1.2f) { w.cut = true; w.how << side << " by " << juce::String (by, 1) << " "; }
            const auto before = image.getClippedImage (w.at).createCopy(); LowLevelGraphicsSoftwareRenderer::drawGlyphs (glyphs, positions, t); w.after = image.getClippedImage (w.at).createCopy();
            // against what was there under each stroke of it: the middle one of them, so a word that is half on a bar counts by its worse half
            std::vector<double> all; const auto fill = fills.back();
            for (int y = 0; y < before.getHeight(); ++y) for (int x = 0; x < before.getWidth(); ++x)
            {
                const auto a = before.getPixelAt (x, y), b = w.after.getPixelAt (x, y); if (a == b) continue;
                w.ink.push_back ({ x, y }); all.push_back (contrast (a, a.overlaidWith (fill)));
            }
            if (juce::SystemStats::getEnvironmentVariable ("TONKORI_WORDS_SAY", {}).isNotEmpty() && all.size() > 3) std::cout << "    word " << w.text << " " << w.at.toString() << " fill " << fill.toDisplayString (true) << " on " << before.getPixelAt (w.ink[0].x, w.ink[0].y).toDisplayString (true) << " n " << all.size() << std::endl;
            if (all.size() < 4) return; std::sort (all.begin(), all.end()); w.contrast = all[all.size() / 4]; words.push_back (std::move (w));
        }

        /** Once all is painted: what lies over each word now. */
        void finish()
        {
            // (a label on a cap is drawn twice, its light edge first: the word is the last of them)
            for (size_t i = words.size(); i-- > 0;) for (size_t j = i + 1; j < words.size(); ++j) if (words[j].text == words[i].text && words[j].at.expanded (1).intersects (words[i].at) && std::abs (words[j].at.getY() - words[i].at.getY()) <= 2) { words.erase (words.begin() + (long) i); break; }
            for (auto& w : words) { int gone = 0; for (auto& p : w.ink) { const auto a = w.after.getPixelAt (p.x, p.y), b = image.getPixelAt (w.at.getX() + p.x, w.at.getY() + p.y); gone += std::abs (a.getBrightness() - b.getBrightness()) > 0.08f || std::abs (a.getSaturation() - b.getSaturation()) > 0.2f; } w.covered = w.ink.empty() ? 0.0 : (double) gone / (double) w.ink.size(); }
        }

        std::vector<Word> words;

    private:
        juce::Image image; std::vector<juce::AffineTransform> places; std::vector<juce::Colour> fills;
        std::map<juce::Typeface*, std::map<int, juce::juce_wchar>> known;
    };
}
