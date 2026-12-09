#pragma once

#include <JuceHeader.h>

/*  Material: each scheme's surface, from the design language (docs: The Fourth Pavilion).

    The rule: material on the structure, clarity in the room. The frame of the DAW (toolbar,
    track headers, Inspector, mixer, status bar, the floor below the last track) carries a
    texture; what is read (waveforms, meters, numbers, text fields) never does.

      Concrete  board-formed beton brut: the planks' horizontal grain, their seams and a few
                air pores (Le Corbusier, La Tourette and the Unite d'Habitation)
      Paper     washi: long fibres, barely there
      Glass     reeded glass: fine vertical ribs, 8 px apart (Toyo Ito's layered translucency)
      Dusk      lime wash: soft brushed plaster (Ronchamp)
      Larch     larch shingles: vertical grain in courses of Modulor widths (Zumthor, Sogn Benedetg)
      Ink       charred formwork: the tree trunks' vertical striations and, rarely, a point of
                light (Zumthor, the Bruder Klaus field chapel)
      Slate     stone strata of uneven thickness (Zumthor, the baths at Vals)
      Signal    none: high contrast stays clean

    Textures are generated once per scheme (512 px tiles, seamless), drawn as a light/dark
    veil over the surface colour, and anchored to the screen so the material runs on across
    neighbouring panels as one wall instead of restarting in each. */

namespace tonkori::ui::material
{
    enum class Kind { none, concrete, washi, reededGlass, limeWash, larch, charred, strata };
    enum class Strength { off = 0, subtle = 1, present = 2 };

    inline Strength& strength() { static Strength s = Strength::subtle; return s; }

    inline Kind kindForScheme (const juce::String& scheme)
    {
        if (scheme == "Concrete") return Kind::concrete;
        if (scheme == "Paper")    return Kind::washi;
        if (scheme == "Glass")    return Kind::reededGlass;
        if (scheme == "Dusk")     return Kind::limeWash;
        if (scheme == "Larch")    return Kind::larch;
        if (scheme == "Ink")      return Kind::charred;
        if (scheme == "Slate")    return Kind::strata;
        return Kind::none;
    }

    inline juce::String describe (Kind k)
    {
        switch (k)
        {
            case Kind::concrete:    return "board-formed concrete";
            case Kind::washi:       return "washi";
            case Kind::reededGlass: return "reeded glass";
            case Kind::limeWash:    return "lime wash";
            case Kind::larch:       return "larch shingle";
            case Kind::charred:     return "charred formwork";
            case Kind::strata:      return "stone strata";
            default:                return "none";
        }
    }

    namespace detail
    {
        constexpr int tileSize = 512;

        /** Seamless value noise on a periodic lattice (period divides the tile). */
        struct Noise
        {
            explicit Noise (juce::uint32 seed)
            {
                juce::Random r ((juce::int64) seed);
                for (auto& v : values) v = r.nextFloat() * 2.0f - 1.0f;
            }

            float at (float x, float y, int period) const
            {
                const float fx = x * (float) period / (float) tileSize, fy = y * (float) period / (float) tileSize;
                const int x0 = (int) std::floor (fx), y0 = (int) std::floor (fy);
                const float tx = smooth (fx - (float) x0), ty = smooth (fy - (float) y0);
                auto v = [this, period] (int ix, int iy)
                {
                    ix = ((ix % period) + period) % period; iy = ((iy % period) + period) % period;
                    return values[(size_t) ((iy * 131 + ix * 17) & 4095)];
                };
                const float a = v (x0, y0) + (v (x0 + 1, y0) - v (x0, y0)) * tx;
                const float b = v (x0, y0 + 1) + (v (x0 + 1, y0 + 1) - v (x0, y0 + 1)) * tx;
                return a + (b - a) * ty;
            }

            /** Octaves: 4, 8, 16, 32... cells across the tile. */
            float fbm (float x, float y, int firstPeriod, int octaves) const
            {
                float sum = 0, amp = 1, norm = 0;
                int p = firstPeriod;
                for (int o = 0; o < octaves; ++o) { sum += at (x, y, p) * amp; norm += amp; amp *= 0.5f; p *= 2; }
                return sum / norm;
            }

            static float smooth (float t) { return t * t * (3.0f - 2.0f * t); }
            std::array<float, 4096> values {};
        };

        /** The texture as a signed field, -1 (darker) to +1 (lighter), per pixel of the tile. */
        inline std::vector<float> field (Kind kind)
        {
            const int n = tileSize;
            std::vector<float> f ((size_t) (n * n), 0.0f);
            auto px = [&f, n] (int x, int y) -> float& { return f[(size_t) ((((y % n) + n) % n) * n + (((x % n) + n) % n))]; };
            Noise noise (0x7e5a + (juce::uint32) kind * 977);
            juce::Random r (0x51ed + (juce::int64) kind * 31);

            switch (kind)
            {
                case Kind::concrete:
                {
                    // planks in a Modulor rhythm (27, 43, 27, 33, 43...), each a slightly different pour
                    const int planks[] { 27, 43, 27, 33, 43, 27, 53, 33, 43, 27, 33, 53, 43, 27 };
                    int y = 0, i = 0;
                    std::vector<int> plankOf ((size_t) n), seam ((size_t) n, 0);
                    std::vector<float> tone;
                    while (y < n) { const int h = planks[i % 14]; for (int k = 0; k < h && y + k < n; ++k) plankOf[(size_t) (y + k)] = i; seam[(size_t) std::min (n - 1, y + h - 1)] = 1; tone.push_back (r.nextFloat() * 0.5f - 0.25f); y += h; ++i; }
                    for (int yy = 0; yy < n; ++yy)
                        for (int x = 0; x < n; ++x)
                        {
                            const int p = plankOf[(size_t) yy];
                            float v = tone[(size_t) p];
                            v += 0.55f * noise.at ((float) x, (float) yy * 9.0f + (float) p * 37.0f, 16);          // the boards' grain, drawn out along x
                            v += 0.25f * noise.fbm ((float) x, (float) yy, 8, 4);
                            if (seam[(size_t) yy]) v -= 0.9f;
                            px (x, yy) = v;
                        }
                    for (int k = 0; k < 70; ++k)                                                            // air pores
                    {
                        const int cx = r.nextInt (n), cy = r.nextInt (n), rad = 1 + r.nextInt (2);
                        for (int dy = -rad; dy <= rad; ++dy) for (int dx = -rad; dx <= rad; ++dx) if (dx * dx + dy * dy <= rad * rad) px (cx + dx, cy + dy) -= 1.2f;
                    }
                    break;
                }
                case Kind::washi:
                {
                    for (int yy = 0; yy < n; ++yy) for (int x = 0; x < n; ++x) px (x, yy) = 0.35f * noise.fbm ((float) x, (float) yy, 32, 3);
                    for (int k = 0; k < 900; ++k)                                                           // fibres: long, thin, slightly curved
                    {
                        float x = (float) r.nextInt (n), y = (float) r.nextInt (n);
                        float a = r.nextFloat() * juce::MathConstants<float>::twoPi;
                        const float tone = r.nextBool() ? 0.9f : -0.6f;
                        const int len = 20 + r.nextInt (70);
                        for (int s = 0; s < len; ++s) { px ((int) x, (int) y) += tone; a += (r.nextFloat() - 0.5f) * 0.12f; x += std::cos (a); y += std::sin (a); }
                    }
                    break;
                }
                case Kind::reededGlass:
                {
                    for (int yy = 0; yy < n; ++yy)
                        for (int x = 0; x < n; ++x)
                        {
                            const float phase = (float) (x % 8) / 8.0f;                                    // a rib every 8 px
                            float v = 0.8f * std::cos (phase * juce::MathConstants<float>::twoPi);
                            v += 0.25f * noise.at ((float) x * 0.25f, (float) yy, 64);                      // the pour's faint vertical drift
                            px (x, yy) = v;
                        }
                    break;
                }
                case Kind::limeWash:
                {
                    for (int yy = 0; yy < n; ++yy)
                        for (int x = 0; x < n; ++x)
                        {
                            float v = noise.fbm ((float) x, (float) yy, 4, 5);
                            v += 0.35f * noise.at ((float) x * 0.6f + (float) yy * 0.8f, (float) yy * 0.6f - (float) x * 0.8f, 32);   // brush, at an angle
                            px (x, yy) = v * 1.3f;
                        }
                    break;
                }
                case Kind::larch:
                {
                    // shingle courses of Modulor widths, joints staggered
                    const int widths[] { 33, 53, 33, 86, 53, 33, 53, 86, 33, 53 };
                    std::vector<int> course ((size_t) n), edge ((size_t) n, 0);
                    int x = 0, i = 0;
                    while (x < n) { const int w = widths[i % 10]; for (int k = 0; k < w && x + k < n; ++k) course[(size_t) (x + k)] = i; edge[(size_t) std::min (n - 1, x + w - 1)] = 1; x += w; ++i; }
                    for (int yy = 0; yy < n; ++yy)
                        for (int xx = 0; xx < n; ++xx)
                        {
                            const int c = course[(size_t) xx];
                            const int joint = (c * 97) % 140;                                               // where this course's shingles end
                            float v = 0.7f * noise.at ((float) xx * 6.0f + (float) c * 53.0f, (float) yy * 0.5f, 16);   // grain, drawn out along y
                            v += 0.35f * std::sin ((float) xx * 0.9f + 3.0f * noise.at ((float) xx, (float) yy, 8));
                            v += 0.15f * ((c % 3) - 1);
                            if (edge[(size_t) xx]) v -= 0.8f;
                            if (((yy + joint) % 140) == 0) v -= 0.9f;
                            px (xx, yy) = v;
                        }
                    break;
                }
                case Kind::charred:
                {
                    for (int yy = 0; yy < n; ++yy)
                        for (int x = 0; x < n; ++x)
                        {
                            float v = 0.8f * noise.at ((float) x * 5.0f, (float) yy * 0.35f, 32);         // the trunks' striations, vertical
                            v += 0.35f * noise.fbm ((float) x, (float) yy, 16, 3);
                            px (x, yy) = v;
                        }
                    for (int k = 0; k < 4; ++k)                                                             // a few points of light, like the chapel's glass stops
                    {
                        const int cx = 20 + r.nextInt (n - 40), cy = 20 + r.nextInt (n - 40);
                        for (int dy = -3; dy <= 3; ++dy) for (int dx = -3; dx <= 3; ++dx)
                        {
                            const float d = std::sqrt ((float) (dx * dx + dy * dy));
                            if (d <= 3.0f) px (cx + dx, cy + dy) += d < 0.8f ? 9.0f : 2.5f * (1.0f - d / 3.0f);
                        }
                    }
                    break;
                }
                case Kind::strata:
                {
                    std::vector<float> layerTone ((size_t) n);
                    std::vector<int> isEdge ((size_t) n, 0);
                    int y = 0;
                    while (y < n) { const int h = 4 + r.nextInt (17); const float t = r.nextFloat() * 0.8f - 0.4f; for (int k = 0; k < h && y + k < n; ++k) layerTone[(size_t) (y + k)] = t; isEdge[(size_t) y] = 1; y += h; }
                    for (int yy = 0; yy < n; ++yy)
                        for (int x = 0; x < n; ++x)
                        {
                            float v = layerTone[(size_t) yy];
                            v += 0.3f * noise.at ((float) x, (float) yy * 4.0f, 32);                       // cleft, along the bed
                            v += 0.2f * noise.fbm ((float) x, (float) yy, 16, 3);
                            if (isEdge[(size_t) yy]) v -= 0.5f;
                            px (x, yy) = v;
                        }
                    break;
                }
                default: break;
            }
            return f;
        }

        /** The tile: white where the field is positive, black where negative, alpha by magnitude. */
        inline juce::Image makeTile (Kind kind, bool darkSurface, Strength s)
        {
            const int n = tileSize;
            juce::Image img (juce::Image::ARGB, n, n, true);
            if (kind == Kind::none || s == Strength::off) return img;
            const auto f = field (kind);
            // a light veil reads on dark surfaces, a dark one on light; both kept faint
            const float base = (s == Strength::present ? 0.085f : 0.034f) * (darkSurface ? 1.15f : 1.0f);
            juce::Image::BitmapData data (img, juce::Image::BitmapData::writeOnly);
            for (int y = 0; y < n; ++y)
                for (int x = 0; x < n; ++x)
                {
                    const float v = juce::jlimit (-1.5f, 1.5f, f[(size_t) (y * n + x)]);
                    const float a = juce::jlimit (0.0f, 1.0f, std::abs (v) * base);
                    const auto c = v >= 0 ? juce::Colours::white : juce::Colours::black;
                    data.setPixelColour (x, y, c.withAlpha (a));
                }
            return img;
        }

        struct Key
        {
            Kind kind; bool dark; Strength strength;
            bool operator< (const Key& o) const { return std::tie (kind, dark, strength) < std::tie (o.kind, o.dark, o.strength); }
        };
        inline std::map<Key, juce::Image>& cache() { static std::map<Key, juce::Image> c; return c; }
    }

    /** A scheme's tile at a strength (made the first time it is asked for, then kept). */
    inline const juce::Image& tile (Kind kind, bool darkSurface, Strength s)
    {
        auto& c = detail::cache();
        const detail::Key key { kind, darkSurface, s };
        auto it = c.find (key);
        if (it == c.end()) it = c.emplace (key, detail::makeTile (kind, darkSurface, s)).first;
        return it->second;
    }

    inline const juce::Image& tile (Kind kind, bool darkSurface) { return tile (kind, darkSurface, strength()); }

    /** Fills area of comp with the surface colour and the scheme's material over it. The texture
        is anchored to the screen, so it runs on across neighbouring panels. */
    inline void fill (juce::Graphics& g, juce::Component& comp, juce::Rectangle<int> area, juce::Colour surface,
                      const juce::String& scheme)
    {
        g.setColour (surface);
        g.fillRect (area);
        const auto kind = kindForScheme (scheme);
        if (kind == Kind::none || strength() == Strength::off) return;
        const auto& t = tile (kind, surface.getPerceivedBrightness() < 0.5f);
        if (! t.isValid()) return;
        juce::Point<int> origin;
        if (comp.isShowing()) origin = comp.getScreenPosition();
        g.setTiledImageFill (t, -origin.x, -origin.y, 1.0f);
        g.fillRect (area);
    }

    //==============================================================================
    /** The ondulatoire rhythm (Le Corbusier and Xenakis, La Tourette): mullion weights that
        follow a Modulor sequence instead of repeating evenly. i is the mullion's index. */
    inline float mullionWeight (int i)
    {
        static const float w[] { 1.0f, 0.45f, 0.7f, 0.45f, 1.0f, 0.45f, 0.45f, 0.7f, 0.45f, 1.0f, 0.7f, 0.45f, 0.45f };
        return w[((i % 13) + 13) % 13];
    }

    /** A perforated rule, bricks in a staggered bond with gaps between (Zumthor, Kolumba): two
        courses of short bars along area. glow (0..1) lights the gaps, as light through a screen. */
    inline void perforatedRule (juce::Graphics& g, juce::Rectangle<float> area, juce::Colour brick, juce::Colour light, float glow)
    {
        const float h = std::max (1.0f, area.getHeight() * 0.5f - 0.5f);
        const float brickW = 13.0f, gap = 3.0f;
        for (int course = 0; course < 2; ++course)
        {
            const float y = area.getY() + (float) course * (h + 1.0f);
            const float shift = course == 0 ? 0.0f : (brickW + gap) * 0.5f;
            if (glow > 0.001f)
            {
                g.setColour (light.withAlpha (juce::jlimit (0.0f, 1.0f, glow)));
                g.fillRect (area.getX(), y, area.getWidth(), h);
            }
            g.setColour (brick);
            for (float x = area.getX() - shift; x < area.getRight(); x += brickW + gap)
            {
                const float x0 = std::max (x, area.getX()), x1 = std::min (x + brickW, area.getRight());
                if (x1 > x0) g.fillRect (x0, y, x1 - x0, h);
            }
        }
    }
}
