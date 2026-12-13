#pragma once

#include "VideoTracks.h"
#include "../model/Timecode.h"
#include <map>

/*  Build 57: what each video track shows, decoded; the timecode overlay; the times the Video Universe shows.

    A Reader keeps one decoder per file (a track's clips may be ProRes, DNxHD, H.264, MPEG-2 or any codec FFmpeg reads,
    side by side), the eight most recently used open. Satellite tracks, muted tracks and offline clips decode nothing:
    they show a slate with the track, the clip and the session timecode. Not thread-safe: one Reader per thread.

    Picture and sound in sync: the picture shown is the one at the time being heard, the transport's position less
    the output latency while playing, less the session's picture offset (SessionVideo::syncOffsetMs), the same rule
    as the video window since Build 22. */

namespace tonkori::video::tracks
{
    /** The timeline time whose picture is on screen while the transport is at `transportSeconds`. */
    inline double pictureTime (bool playing, double transportSeconds, double outputLatencySeconds, double offsetMs)
    {
        return transportSeconds - (playing ? outputLatencySeconds : 0.0) - offsetMs / 1000.0;
    }

    /** The overlay's text: the session's timecode at timeline time t, exactly as the ruler and counters show it. */
    inline juce::String overlayText (const te::Edit& e, double seconds, juce::PropertiesFile* props = nullptr)
    {
        return tonkori::tc::format (e, te::TimePosition::fromSeconds (seconds), props);
    }

    /** Draws the timecode overlay (burn-in style: white on a dark box), at the bottom centre of `area`. */
    inline void drawOverlay (juce::Graphics& g, juce::Rectangle<int> area, const juce::String& text, float scale = 1.0f)
    {
        const float h = juce::jlimit (12.0f, 64.0f, area.getHeight() * 0.07f * scale);
        juce::Font f (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), h, juce::Font::bold));
        const int w = (int) std::ceil (juce::GlyphArrangement::getStringWidth (f, text)) + (int) h;
        auto box = juce::Rectangle<int> (w, (int) (h * 1.4f)).withCentre ({ area.getCentreX(), area.getBottom() - (int) (h * 1.4f) });
        g.setColour (juce::Colours::black.withAlpha (0.72f));
        g.fillRect (box);
        g.setColour (juce::Colours::white);
        g.setFont (f);
        g.drawText (text, box, juce::Justification::centred, false);
    }

    /** The slate for a track that shows no decoded picture at this time. */
    inline juce::Image slate (const juce::String& trackName, const At& at, const juce::String& timecode, int w, int h)
    {
        juce::Image img (juce::Image::ARGB, juce::jmax (16, w), juce::jmax (9, h), true);
        juce::Graphics g (img);
        const bool sat = at.what == At::What::satellite;
        g.fillAll (sat ? juce::Colour (0xff14303a) : juce::Colour (0xff2a1a1a));
        g.setColour (juce::Colours::white.withAlpha (0.12f));
        for (int x = -img.getHeight(); x < img.getWidth(); x += 24) g.drawLine ((float) x, (float) img.getHeight(), (float) (x + img.getHeight()), 0.0f, 6.0f);
        juce::String what;
        switch (at.what)
        {
            case At::What::satellite: what = "SATELLITE: picture played by the video satellite"; break;
            case At::What::offline:   what = "OFFLINE: " + at.clip.file.getFileName() + " not found"; break;
            case At::What::muted:     what = "MUTED"; break;
            default:                  what = "NO PICTURE"; break;
        }
        g.setColour (juce::Colours::white);
        g.setFont (juce::FontOptions (juce::jmax (10.0f, img.getHeight() * 0.07f), juce::Font::bold));
        auto r = img.getBounds().reduced (img.getWidth() / 12, img.getHeight() / 5);
        g.drawFittedText (trackName + "\n" + what + (at.clip.name.isNotEmpty() ? "\n" + at.clip.name + "  +" + juce::String (at.source, 3) + " s" : juce::String())
                              + "\n" + timecode, r, juce::Justification::centred, 5);
        return img;
    }

    //==============================================================================
    class Reader
    {
    public:
        /** The picture `track` shows at timeline time t, fitted into w x h (a slate where there is no decoded picture,
            an empty image where the track shows nothing). `atOut` receives what the track shows. */
        juce::Image frame (const Track& track, double t, int w, int h, const juce::String& timecode = {}, At* atOut = nullptr)
        {
            const auto at = resolve (track, t);
            if (atOut != nullptr) *atOut = at;
            switch (at.what)
            {
                case At::What::nothing: return {};
                case At::What::picture:
                {
                    if (auto* vf = decoderFor (at.clip.file)) return vf->frameAt (at.source, w, h);
                    At off = at; off.what = At::What::offline;
                    if (atOut != nullptr) *atOut = off;
                    return slate (track.name, off, timecode, w, h);
                }
                default: return slate (track.name, at, timecode, w, h);
            }
        }

        /** Decoders opened since this Reader was made (one per file, reused). */
        int decodersOpened() const { return opened; }
        int decodersOpen() const   { return (int) open.size(); }
        void closeAll()            { open.clear(); order.clear(); }

    private:
        VideoFile* decoderFor (const juce::File& f)
        {
            const auto key = f.getFullPathName();
            if (auto it = open.find (key); it != open.end())
            {
                order.removeString (key); order.add (key);
                return it->second.get();
            }
            juce::String err;
            auto vf = VideoFile::open (f, err);
            if (vf == nullptr) return nullptr;
            ++opened;
            auto* raw = vf.get();
            open[key] = std::move (vf);
            order.add (key);
            while (order.size() > 8) { open.erase (order[0]); order.remove (0); }
            return raw;
        }

        std::map<juce::String, std::unique_ptr<VideoFile>> open;
        juce::StringArray order;
        int opened = 0;
    };

    //==============================================================================
    /** The Video Universe: every track's picture across the whole session, one row per track. */
    namespace universe
    {
        struct Layout
        {
            double length = 0;          // seconds shown: the session's video end, at least one second
            int width = 0;              // pixels
            double xToTime (float x) const { return width > 0 ? juce::jlimit (0.0, length, (double) x / width * length) : 0.0; }
            float timeToX (double t) const { return length > 0 ? (float) (t / length * width) : 0.0f; }
            /** The times of the thumbnails across a row whose thumbnails are `thumbWidth` wide: each tile's centre. */
            std::vector<double> tileTimes (int thumbWidth) const
            {
                std::vector<double> out;
                if (thumbWidth <= 0 || width <= 0) return out;
                for (int x = 0; x < width; x += thumbWidth) out.push_back (xToTime ((float) x + thumbWidth * 0.5f));
                return out;
            }
        };

        inline Layout layoutFor (const std::vector<Track>& tracks, double sessionLength, int width)
        {
            Layout l;
            l.length = juce::jmax (1.0, juce::jmax (end (tracks), sessionLength));
            l.width = width;
            return l;
        }
    }
}
