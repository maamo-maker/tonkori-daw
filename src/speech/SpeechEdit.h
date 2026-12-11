#pragma once

#include <JuceHeader.h>
#include "speech/Transcript.h"
#include "model/Takes.h"
#include "model/TempoWarp.h"

/*  Speech-to-Text in a session: transcripts kept in the session (TKTRANSCRIPTS, one per audio file), the words a
    clip plays and where they fall on the timeline, search across the session, Separate Clip by Word, and the
    transcription lane (the words along the bottom of each clip, when View > Transcription Lane is on). */

namespace tonkori::speech
{
    namespace te = tracktion;

    inline const juce::Identifier& transcriptsType()   { static const juce::Identifier id ("TKTRANSCRIPTS"); return id; }
    inline const juce::Identifier& laneShownProp()     { static const juce::Identifier id ("tkTranscriptLane"); return id; }

    inline bool laneShown (te::Edit& e)                 { return (bool) e.state.getProperty (laneShownProp(), false); }
    inline void setLaneShown (te::Edit& e, bool on)     { e.state.setProperty (laneShownProp(), on, nullptr); }

    /** Keeps a transcript in the session (replacing an older one of the same file). Not an edit: no undo step. */
    inline void store (te::Edit& e, const Transcript& t)
    {
        auto all = e.state.getOrCreateChildWithName (transcriptsType(), nullptr);
        for (int i = all.getNumChildren(); --i >= 0;)
            if (all.getChild (i).getProperty ("file").toString() == t.file) all.removeChild (i, nullptr);
        all.appendChild (t.toTree(), nullptr);
        all.setProperty ("rev", (int) all.getProperty ("rev", 0) + 1, nullptr);
    }

    inline void forget (te::Edit& e, const juce::String& file)
    {
        auto all = e.state.getChildWithName (transcriptsType());
        for (int i = all.getNumChildren(); --i >= 0;)
            if (all.getChild (i).getProperty ("file").toString() == file) all.removeChild (i, nullptr);
        all.setProperty ("rev", (int) all.getProperty ("rev", 0) + 1, nullptr);
    }

    /** The session's transcript of a file (read once per change: painting asks for it often). */
    inline std::shared_ptr<const Transcript> transcriptOf (te::Edit& e, const juce::String& file)
    {
        struct Cache { const te::Edit* edit = nullptr; int rev = -1; std::map<juce::String, std::shared_ptr<const Transcript>> byFile; };
        static Cache cache;
        auto all = e.state.getChildWithName (transcriptsType());
        if (! all.isValid()) return {};
        const int rev = all.getProperty ("rev", 0);
        if (cache.edit != &e || cache.rev != rev)
        {
            cache = {};
            cache.edit = &e;
            cache.rev = rev;
            for (auto t : all)
                if (t.hasType (Transcript::treeType))
                    cache.byFile[t.getProperty ("file").toString()] = std::make_shared<const Transcript> (Transcript::fromTree (t));
        }
        auto it = cache.byFile.find (file);
        return it != cache.byFile.end() ? it->second : nullptr;
    }

    inline std::shared_ptr<const Transcript> transcriptOf (te::Edit& e, te::WaveAudioClip& c)
    {
        return transcriptOf (e, c.getOriginalFile().getFullPathName());
    }

    //==============================================================================
    /** Where a moment of a clip's source plays on the timeline (its speed taken into account; a warped clip
        follows its warp markers only roughly, so cutting refuses those). */
    inline double toTimeline (te::AudioClipBase& c, double sourceSeconds)
    {
        const auto pos = c.getPosition();
        const double speed = juce::jmax (0.001, c.getSpeedRatio());
        return pos.getStart().inSeconds() + (sourceSeconds - pos.getOffset().inSeconds() * speed) / speed;
    }

    /** The part of its source a clip plays, in source seconds. */
    inline std::pair<double, double> sourceRange (te::AudioClipBase& c)
    {
        const auto pos = c.getPosition();
        const double speed = juce::jmax (0.001, c.getSpeedRatio());
        const double from = pos.getOffset().inSeconds() * speed;
        return { from, from + pos.getLength().inSeconds() * speed };
    }

    inline bool isWarped (te::AudioClipBase& c)      { return ! tonkori::tempo::markers (c).empty(); }

    //==============================================================================
    struct SessionHit
    {
        te::WaveAudioClip* clip = nullptr;
        te::AudioTrack* track = nullptr;
        double start = 0, end = 0;          // timeline seconds
        juce::String said;                  // the words found, with a word either side
    };

    /** Every place a phrase is said in the session's clips (what plays: the main lanes), in time order. */
    inline std::vector<SessionHit> searchSession (te::Edit& e, const juce::String& query)
    {
        std::vector<SessionHit> out;
        for (auto* t : te::getAudioTracks (e))
            for (auto* c : tonkori::takes::clipsOnLane (*t, 0))
                if (auto* wc = dynamic_cast<te::WaveAudioClip*> (c))
                    if (auto tr = transcriptOf (e, *wc))
                    {
                        const auto [from, to] = sourceRange (*wc);
                        for (auto& h : search (*tr, query))
                        {
                            if (h.start < from - 1.0e-6 || h.end > to + 1.0e-6) continue;
                            juce::StringArray said;
                            for (int i = juce::jmax (0, h.first - 1); i <= juce::jmin ((int) tr->words.size() - 1, h.last + 1); ++i)
                                said.add (i < h.first || i > h.last ? tr->words[(size_t) i].text : "[" + tr->words[(size_t) i].text + "]");
                            out.push_back ({ wc, t, toTimeline (*wc, h.start), toTimeline (*wc, h.end), said.joinIntoString (" ") });
                        }
                    }
        std::sort (out.begin(), out.end(), [] (const SessionHit& a, const SessionHit& b) { return a.start < b.start; });
        return out;
    }

    //==============================================================================
    /** Reads the part of a clip's source it plays, mixed to mono (for finding the quiet between words). */
    inline std::vector<float> readSourceMono (te::WaveAudioClip& c, juce::AudioFormatManager& fm, double from, double to, double& rate)
    {
        std::vector<float> mono;
        std::unique_ptr<juce::AudioFormatReader> r (fm.createReaderFor (c.getOriginalFile()));
        if (r == nullptr) return mono;
        rate = r->sampleRate;
        const auto a = juce::jlimit ((juce::int64) 0, r->lengthInSamples, (juce::int64) std::floor (from * rate));
        const auto b = juce::jlimit (a, r->lengthInSamples, (juce::int64) std::ceil (to * rate));
        mono.assign ((size_t) (b - a), 0.0f);
        juce::AudioBuffer<float> buf ((int) r->numChannels, 65536);
        for (auto pos = a; pos < b; pos += 65536)
        {
            const int n = (int) std::min<juce::int64> (65536, b - pos);
            r->read (&buf, 0, n, pos, true, true);
            for (int ch = 0; ch < (int) r->numChannels; ++ch)
                juce::FloatVectorOperations::addWithMultiply (mono.data() + (pos - a), buf.getReadPointer (ch), 1.0f / (float) r->numChannels, n);
        }
        return mono;
    }

    struct SeparateResult
    {
        int pieces = 0, words = 0;
        juce::String problem;               // why nothing was cut
    };

    /** Separate Clip by Word: the clip becomes a clip per word (named by it) and a clip per pause, cut where the
        audio is quietest near each word's edge. The pieces play exactly what the clip played. */
    inline SeparateResult separateByWord (te::Edit& e, te::WaveAudioClip& c, juce::AudioFormatManager& fm, double pauseSeconds = 0.25)
    {
        SeparateResult r;
        auto tr = transcriptOf (e, c);
        if (tr == nullptr) { r.problem = c.getName() + " has no transcript yet (Transcribe Selected Clips first)"; return r; }
        if (isWarped (c)) { r.problem = c.getName() + " is warped: Separate Clip by Word works on clips without warp markers"; return r; }
        auto* track = dynamic_cast<te::ClipTrack*> (c.getTrack());
        if (track == nullptr) return r;
        const auto [from, to] = sourceRange (c);
        double rate = 0;
        const auto mono = readSourceMono (c, fm, from, to, rate);
        if (mono.empty() || rate <= 0) { r.problem = "Cannot read " + c.getOriginalFile().getFileName(); return r; }

        // the plan, in source seconds counted from the start of what was read
        Transcript shifted = *tr;
        for (auto& w : shifted.words) { w.start -= std::floor (from * rate) / rate; w.end -= std::floor (from * rate) / rate; }
        const double readStart = std::floor (from * rate) / rate;
        const Energy energy (mono.data(), (juce::int64) mono.size(), rate);
        const auto pieces = piecesByWord (shifted, energy, from - readStart, to - readStart, pauseSeconds);
        if (pieces.size() < 2) { r.problem = c.getName() + ": no whole word inside it to separate"; return r; }

        // cut at each piece's start (after the first), on the timeline, left to right
        te::Clip* current = &c;
        const auto baseName = c.getName();
        for (size_t i = 0; i < pieces.size(); ++i)
        {
            const auto& p = pieces[i];
            const auto name = p.word >= 0 ? tr->words[(size_t) p.word].text.trimCharactersAtEnd (".,;:!?").trimCharactersAtStart ("\"'")
                                          : juce::String ("(pause)");
            if (i + 1 < pieces.size())
            {
                // a sample's precision: cuts land on the file's own samples
                const double cutSource = std::round ((pieces[i + 1].start + readStart) * rate) / rate;
                const auto at = te::TimePosition::fromSeconds (toTimeline (c, cutSource));
                const auto cp = current->getPosition();
                if (at <= cp.getStart() || at >= cp.getEnd()) continue;
                auto* right = track->splitClip (*current, at);
                current->setName (name.isEmpty() ? baseName : name);
                ++r.pieces;
                if (p.word >= 0) ++r.words;
                if (right == nullptr) break;
                current = right;
            }
            else
            {
                current->setName (name.isEmpty() ? baseName : name);
                ++r.pieces;
                if (p.word >= 0) ++r.words;
            }
        }
        return r;
    }

    //==============================================================================
    /** The transcription lane: the clip's words along the bottom of its area. */
    inline void drawWords (juce::Graphics& g, te::Edit& e, te::AudioClipBase& c, juce::Rectangle<float> area,
                           const std::function<float (double)>& timeToX, float alpha)
    {
        if (! laneShown (e) || area.getHeight() < 22.0f) return;
        auto* wc = dynamic_cast<te::WaveAudioClip*> (&c);
        if (wc == nullptr) return;
        auto tr = transcriptOf (e, *wc);
        if (tr == nullptr) return;
        const auto [from, to] = sourceRange (c);
        auto band = area.removeFromBottom (juce::jmin (16.0f, area.getHeight() * 0.4f));
        g.setColour (juce::Colours::black.withAlpha (0.35f * alpha));
        g.fillRect (band);
        g.setFont (juce::FontOptions (11.0f));
        const juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (band.toNearestInt());
        float lastRight = -1.0e9f;
        for (auto i : tr->wordsBetween (from, to))
        {
            const auto& w = tr->words[(size_t) i];
            const float x0 = timeToX (toTimeline (c, w.start)), x1 = timeToX (toTimeline (c, w.end));
            if (x1 < band.getX() || x0 > band.getRight()) continue;
            const auto box = juce::Rectangle<float> (x0, band.getY() + 1.0f, juce::jmax (2.0f, x1 - x0), band.getHeight() - 2.0f);
            g.setColour (juce::Colours::white.withAlpha ((w.p < 0.5f ? 0.10f : 0.18f) * alpha));
            g.fillRoundedRectangle (box, 2.0f);
            const auto width = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), w.text);
            if (x0 >= lastRight && box.getWidth() + 30.0f > width)
            {
                g.setColour (juce::Colours::white.withAlpha ((w.p < 0.5f ? 0.55f : 0.9f) * alpha));
                g.drawText (w.text, juce::Rectangle<float> (x0 + 2.0f, band.getY(), juce::jmax (box.getWidth(), width + 2.0f), band.getHeight()),
                            juce::Justification::centredLeft, false);
                lastRight = x0 + width + 6.0f;
            }
        }
    }
}
