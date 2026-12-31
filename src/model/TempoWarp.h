#pragma once
// Tempo map and warp: tempo detection (tempo and first beat), the session's tempo and metre,
// clips that follow the session tempo, and warp markers (manual, from transients, quantised).

#include <JuceHeader.h>
#include "midi/ClipStream.h"
#include "StretchFile.h"

namespace te = tracktion;

namespace tonkori::tempo
{
    struct Estimate { double bpm = 0, firstBeat = 0, confidence = 0; };

    /** Onset strength (positive spectral flux, local mean removed), one value per hop: all that is kept of the audio. False if
        stopped. */
    inline bool onsetEnvelope (const notes::MonoSource& x, double fs, int& hopOut, std::vector<float>& out, const notes::KeepGoing& keepGoing = {})
    {
        const int order = fs > 60000 ? 12 : 11;
        const int hop = (1 << order) / 8;
        const a2m::Spectra s (x.length, fs, order, hop);
        std::vector<float> e ((size_t) s.numFrames, 0.0f);
        std::vector<double> before ((size_t) s.bins, 0.0);          // the last frame's levels
        if (! s.each (x, keepGoing, [&] (int f, const float* a)
            {
                double sum = 0;
                for (int k = 1; k < s.bins; ++k)
                {
                    const double now = std::log1p (100.0 * a[k]);
                    sum += juce::jmax (0.0, now - before[(size_t) k]);
                    before[(size_t) k] = now;
                }
                if (f > 0) e[(size_t) f] = (float) sum;
            })) return false;
        // remove the slow average (about one second), keep the rises
        const int w = juce::jmax (4, (int) (fs / hop * 0.5));
        out.assign (e.size(), 0.0f);
        double run = 0;
        std::deque<float> win;
        for (size_t i = 0; i < e.size(); ++i)
        {
            win.push_back (e[i]); run += e[i];
            if ((int) win.size() > 2 * w) { run -= win.front(); win.pop_front(); }
            out[i] = juce::jmax (0.0f, e[i] - (float) (run / (double) win.size()));
        }
        hopOut = hop;
        return true;
    }

    /** Tempo (BPM) and the time of the first beat, from audio of any length read as it is needed. Prefers 80-160 BPM (an octave
        choice when ambiguous). False if stopped; no tempo (bpm 0) when there is too little audio. */
    inline bool detect (const notes::MonoSource& x, double fs, Estimate& est, const notes::KeepGoing& keepGoing = {})
    {
        est = {};
        int hop = 256;
        std::vector<float> e;
        if (! onsetEnvelope (x, fs, hop, e, keepGoing)) return false;
        const double frameRate = fs / hop;
        if (e.size() < 64) return true;

        // 1. coarse: autocorrelation over 60-200 BPM with a gentle preference for ~120
        auto acf = [&] (int lag)
        {
            double s = 0;
            for (size_t i = (size_t) lag; i < e.size(); ++i) s += (double) e[i] * e[i - (size_t) lag];
            return s / (double) (e.size() - (size_t) lag);
        };
        double bestScore = -1, bestBpm = 120;
        for (double bpm = 60; bpm <= 200; bpm += 0.5)
        {
            if (keepGoing && ! keepGoing()) return false;
            const double lag = frameRate * 60.0 / bpm;
            const int l0 = (int) std::floor (lag);
            const double fr = lag - l0;
            const double r = (1 - fr) * acf (l0) + fr * acf (l0 + 1);
            const double r2 = (1 - fr) * acf (2 * l0) + fr * acf (2 * l0 + 1);
            const double prior = std::exp (-0.5 * std::pow (std::log2 (bpm / 120.0) / 0.8, 2.0));
            const double score = (r + 0.5 * r2) * prior;
            if (score > bestScore) { bestScore = score; bestBpm = bpm; }
        }

        // 2. fine: comb of pulses, period and phase, interpolating the envelope
        auto at = [&] (double frame)
        {
            if (frame < 0 || frame >= (double) e.size() - 1) return 0.0f;
            const int i = (int) frame;
            const float f = (float) (frame - i);
            return e[(size_t) i] * (1 - f) + e[(size_t) i + 1] * f;
        };
        double bestComb = -1, bestPeriod = 60.0 / bestBpm, bestPhase = 0;
        const double total = (double) e.size() / frameRate;
        for (double period = 60.0 / bestBpm * 0.97; period <= 60.0 / bestBpm * 1.03; period += 0.0002)
        {
            if (keepGoing && ! keepGoing()) return false;
            for (double phase = 0; phase < period; phase += 0.004)
            {
                double s = 0; int k = 0;
                for (double t = phase; t < total; t += period, ++k) s += at (t * frameRate) + 0.5 * at (t * frameRate + 1) + 0.5 * at (t * frameRate - 1);
                s /= juce::jmax (1, k);
                if (s > bestComb) { bestComb = s; bestPeriod = period; bestPhase = phase; }
            }
        }
        // envelope frames are indexed by window start; the flux peaks as an attack crosses
        // the window's rising slope, three quarters of a window in
        const double latency = (double) (hop * 8) * 0.75 / fs;
        est.bpm = 60.0 / bestPeriod;
        est.firstBeat = bestPhase + latency;
        while (est.firstBeat - bestPeriod >= 0) est.firstBeat -= bestPeriod;
        double mean = 0;
        for (auto v : e) mean += v;
        mean /= (double) e.size();
        est.confidence = mean > 0 ? juce::jlimit (0.0, 1.0, (bestComb / mean - 1.0) / 4.0) : 0.0;
        return true;
    }

    /** The same on audio in memory. */
    inline Estimate detect (const float* x, juce::int64 n, double fs)
    {
        Estimate est;
        detect (notes::MonoSource::of (x, n), fs, est);
        return est;
    }

    /** A clip's tempo and first beat as it is heard: at the clip's speed, and backwards when it is reversed. `progress` (0 to 1)
        may return false to stop it; false then. */
    inline bool detect (const a2m::ClipStream& clip, Estimate& est, std::function<bool (double)> progress = {}, std::shared_ptr<std::atomic<bool>> unread = {})
    {
        const auto w = clip.watched (std::move (progress), unread);
        if (! detect (w.source, clip.sampleRate, est, w.keepGoing)) return false;
        est.bpm *= clip.speed;
        est.firstBeat /= clip.speed;
        return true;
    }

    //==============================================================================
    // the session's tempo map
    inline void setSessionTempo (te::Edit& edit, double bpm)
    {
        if (auto* t = edit.tempoSequence.getTempo (0)) t->setBpm (juce::jlimit (20.0, 400.0, bpm));
    }

    /** Adds (or updates) a tempo change at a beat. Engine convention: curve 1 = jump at the change,
        0 = straight ramp to the next change. */
    inline bool isRamp (const te::TempoSetting& t) { return t.getCurve() > -1.0f && t.getCurve() < 1.0f; }

    inline te::TempoSetting* setTempoAt (te::Edit& edit, double beat, double bpm, float curve = 1.0f)
    {
        auto& ts = edit.tempoSequence;
        for (auto* t : ts.getTempos())
            if (std::abs (t->getStartBeat().inBeats() - beat) < 1e-6) { t->setBpm (bpm); t->setCurve (curve); return t; }
        return ts.insertTempo (te::BeatPosition::fromBeats (beat), juce::jlimit (20.0, 400.0, bpm), curve).get();
    }

    inline te::TimeSigSetting* setTimeSigAt (te::Edit& edit, double beat, int numerator, int denominator)
    {
        auto& ts = edit.tempoSequence;
        te::TimeSigSetting* sig = nullptr;
        for (auto* s : ts.getTimeSigs()) if (std::abs (s->getStartBeat().inBeats() - beat) < 1e-6) sig = s;
        if (sig == nullptr) sig = ts.insertTimeSig (te::BeatPosition::fromBeats (beat)).get();
        if (sig != nullptr) { sig->numerator = numerator; sig->denominator = denominator; }
        ts.updateTempoData();
        return sig;
    }

    //==============================================================================
    // clips and the tempo
    /** The clip follows the session tempo (and its changes): its own tempo is given. */
    inline void followSessionTempo (te::AudioClipBase& clip, double clipBpm)
    {
        auto info = clip.getAudioFile().getInfo();
        clip.getLoopInfo().setBpm (clipBpm, info);
        if (clip.getTimeStretchMode() == te::TimeStretcher::disabled) clip.setTimeStretchMode (te::TimeStretcher::defaultMode);
        clip.setUsesProxy (false);    // stretch in real time (follows tempo edits at once, no proxy file)
        clip.setAutoTempo (true);
    }

    //==============================================================================
    // Warp markers. Each marker pins a moment of the source (seconds in the file) to where it should
    // play (seconds on the same axis); audio between markers stretches. The warped audio is rendered
    // offline with Rubber Band R3 (keyframes on the markers, transients kept sharp) into the session's
    // "Warped Audio" folder, and the clip plays that file; Clear Warp restores the original.
    inline const juce::Identifier warpProp { "tkWarpMarkers" }, warpSourceProp { "tkWarpSource" },
                                  warpPlayedProp { "tkWarpPlayed" };       // the markers the file the clip plays was made with

    struct Marker { double source, target; };

    inline std::vector<Marker> markersFrom (const juce::String& text)
    {
        std::vector<Marker> out;
        for (auto& tok : juce::StringArray::fromTokens (text, ";", {}))
        {
            auto parts = juce::StringArray::fromTokens (tok, ",", {});
            if (parts.size() == 2) out.push_back ({ parts[0].getDoubleValue(), parts[1].getDoubleValue() });
        }
        std::sort (out.begin(), out.end(), [] (const Marker& a, const Marker& b) { return a.source < b.source; });
        return out;
    }

    inline juce::String textOf (std::vector<Marker> m)
    {
        std::sort (m.begin(), m.end(), [] (const Marker& a, const Marker& b) { return a.source < b.source; });
        juce::StringArray toks;
        for (auto& x : m) toks.add (juce::String (x.source, 6) + "," + juce::String (x.target, 6));
        return toks.joinIntoString (";");
    }

    inline std::vector<Marker> markers (te::AudioClipBase& clip) { return markersFrom (clip.state.getProperty (warpProp).toString()); }

    inline void setMarkers (te::AudioClipBase& clip, std::vector<Marker> m, juce::UndoManager* um)
    {
        clip.state.setProperty (warpProp, textOf (std::move (m)), um);
    }

    /** The original (unwarped) file of a clip. */
    inline juce::File originalOf (te::AudioClipBase& clip)
    {
        const auto o = clip.state.getProperty (warpSourceProp).toString();
        return o.isNotEmpty() ? juce::File (o) : clip.getOriginalFile();
    }

    /** Where a source moment plays now (piecewise linear between markers; outside them, unmoved offsets). */
    inline double warpedTime (const std::vector<Marker>& m, double source)
    {
        if (m.empty()) return source;
        if (source <= m.front().source) return source + (m.front().target - m.front().source);
        for (size_t i = 0; i + 1 < m.size(); ++i)
            if (source <= m[i + 1].source)
            {
                const double f = (source - m[i].source) / juce::jmax (1e-9, m[i + 1].source - m[i].source);
                return m[i].target + f * (m[i + 1].target - m[i].target);
            }
        return source + (m.back().target - m.back().source);
    }

    inline double editTimeOfSource (te::AudioClipBase& clip, double sourceTime)
    {
        const auto p = clip.getPosition();
        return p.getStart().inSeconds() + warpedTime (markers (clip), sourceTime) - p.getOffset().inSeconds();
    }

    /** The stretcher that takes audio of this rate and length through the markers (pins at both ends). */
    inline stretch::Setup setupFor (std::vector<Marker> m, double fs, int channels, juce::int64 length)
    {
        const double dur = (double) length / fs;
        // pin the ends where they are (relative to the nearest marker's shift)
        if (m.empty() || m.front().source > 1e-6) m.insert (m.begin(), { 0.0, m.empty() ? 0.0 : juce::jmax (0.0, m.front().target - m.front().source) });
        if (m.back().source < dur - 1e-6) m.push_back ({ dur, dur + (m.back().target - m.back().source) });
        using RB = stretch::RB;
        stretch::Setup u;
        u.outLength = (juce::int64) std::llround (juce::jmax (0.01, m.back().target) * fs);
        u.feed = 1024;
        u.studyShare = 0.3;
        u.rb = std::make_unique<RB> ((size_t) fs, (size_t) channels, RB::OptionProcessOffline | RB::OptionEngineFiner | RB::OptionChannelsTogether);
        u.rb->setExpectedInputDuration ((size_t) length);
        u.rb->setTimeRatio ((double) u.outLength / (double) length);
        std::map<size_t, size_t> keys;
        for (auto& x : m)
        {
            const auto a = (size_t) juce::jlimit ((juce::int64) 0, length, (juce::int64) std::llround (x.source * fs));
            const auto b = (size_t) juce::jlimit ((juce::int64) 0, u.outLength, (juce::int64) std::llround (x.target * fs));
            if (a > 0 && a < (size_t) length) keys[a] = b;
        }
        u.rb->setKeyFrameMap (keys);
        return u;
    }

    /** A whole buffer through the markers (short pieces, and the tests). */
    inline juce::AudioBuffer<float> renderWarp (const juce::AudioBuffer<float>& in, double fs, std::vector<Marker> m, const std::function<bool (double)>& progress = {})
    {
        auto u = setupFor (std::move (m), fs, juce::jmax (1, in.getNumChannels()), in.getNumSamples());
        return stretch::inMemory (*u.rb, in, (int) u.outLength, u.feed, u.studyShare, progress);
    }

    /** Inverse of warpedTime: which source moment plays at a warped time. */
    inline double sourceOfWarped (const std::vector<Marker>& m, double w)
    {
        if (m.empty()) return w;
        if (w <= m.front().target) return w - (m.front().target - m.front().source);
        for (size_t i = 0; i + 1 < m.size(); ++i)
            if (w <= m[i + 1].target)
            {
                const double f = (w - m[i].target) / juce::jmax (1e-9, m[i + 1].target - m[i].target);
                return m[i].source + f * (m[i + 1].source - m[i].source);
            }
        return w - (m.back().target - m.back().source);
    }

    /** What applying a clip's warp needs: worked out on the message thread, rendered anywhere. */
    struct WarpPlan
    {
        juce::File original, dest;
        std::vector<Marker> markers;
        bool identity = true;
    };

    /** `from`: made of this file instead of the clip's own (the same recording with its spectrum edited). */
    inline WarpPlan planWarp (te::AudioClipBase& clip, juce::File folder = {}, const juce::File& from = {})
    {
        WarpPlan p;
        p.original = from != juce::File() ? from : originalOf (clip);
        p.markers = markers (clip);
        for (auto& x : p.markers) p.identity = p.identity && std::abs (x.target - x.source) < 1e-6;
        if (folder == juce::File())
            folder = te::EditFileOperations (clip.edit).getEditFile().getParentDirectory().getChildFile ("Warped Audio");
        juce::String key;
        for (auto& x : p.markers) key << juce::String (x.source, 5) << ">" << juce::String (x.target, 5) << ";";
        p.dest = folder.getChildFile (p.original.getFileNameWithoutExtension() + " warp " + juce::String::toHexString (key.hashCode64()) + ".wav");
        return p;
    }

    /** Renders the warped file, a stretch at a time (safe on a background thread: files only). `progress` (0 to 1) may return
        false to stop it. */
    inline stretch::Result renderWarpFile (const WarpPlan& p, juce::AudioFormatManager& fm, const std::function<bool (double)>& progress = {})
    {
        if (p.identity || p.dest.existsAsFile()) { stretch::Result there; there.done = true; return there; }
        return stretch::file (fm, p.original, p.dest, [&p] (double fs, int channels, juce::int64 length) { return setupFor (p.markers, fs, channels, length); }, progress);
    }

    /** Points the clip at the rendered file (or back at its original). Message thread. */
    inline void finishWarp (te::AudioClipBase& clip, const WarpPlan& p)
    {
        auto& um = clip.edit.getUndoManager();
        const auto style = te::SourceFileReference::PathStyle::chooseBest;
        if (! p.identity && ! p.dest.existsAsFile()) return;
        if (p.markers.empty()) clip.state.removeProperty (warpPlayedProp, &um);
        else clip.state.setProperty (warpPlayedProp, textOf (p.markers), &um);
        if (p.identity)
        {
            if (clip.state.hasProperty (warpSourceProp)) { clip.getSourceFileReference().setToFile (p.original, style, false); clip.state.removeProperty (warpSourceProp, &um); }
            return;
        }
        if (! clip.state.hasProperty (warpSourceProp)) clip.state.setProperty (warpSourceProp, p.original.getFullPathName(), &um);
        clip.getSourceFileReference().setToFile (p.dest, style, false);
    }

    /** A warp that was cancelled or failed: the markers go back to where the audio the clip plays has them. (A clip warped before
        28 Dec 2026 does not say which those are, and keeps its markers until its next warp.) */
    inline void keepWarp (te::AudioClipBase& clip)
    {
        auto& um = clip.edit.getUndoManager();
        if (clip.state.hasProperty (warpPlayedProp)) clip.state.setProperty (warpProp, clip.state.getProperty (warpPlayedProp), &um);
        else if (! clip.state.hasProperty (warpSourceProp))
        {
            auto m = markers (clip);
            for (auto& x : m) x.target = x.source;
            setMarkers (clip, m, &um);
        }
    }

    /** Plan, render and finish in one go (on the message thread). */
    inline bool applyWarp (te::AudioClipBase& clip, juce::File folder = {})
    {
        const auto p = planWarp (clip, folder);
        if (! renderWarpFile (p, clip.edit.engine.getAudioFileFormatManager().readFormatManager)) return false;
        finishWarp (clip, p);
        return true;
    }

    inline int addMarker (te::AudioClipBase& clip, double sourceTime, juce::UndoManager* um = nullptr)
    {
        auto m = markers (clip);
        for (auto& x : m) if (std::abs (x.source - sourceTime) < 0.002) return -1;
        m.push_back ({ sourceTime, warpedTime (m, sourceTime) });
        setMarkers (clip, m, um);
        auto sorted = markers (clip);
        for (int i = 0; i < (int) sorted.size(); ++i) if (std::abs (sorted[(size_t) i].source - sourceTime) < 1e-6) return i;
        return -1;
    }

    /** Moves a marker so that its source moment plays at a new edit time; keeps the order. */
    inline void moveMarkerToEditTime (te::AudioClipBase& clip, int index, double editTime, juce::UndoManager* um = nullptr)
    {
        auto m = markers (clip);
        if (index < 0 || index >= (int) m.size()) return;
        const auto p = clip.getPosition();
        double target = editTime - p.getStart().inSeconds() + p.getOffset().inSeconds();
        const double lo = index > 0 ? m[(size_t) index - 1].target + 0.005 : -1e9;
        const double hi = index + 1 < (int) m.size() ? m[(size_t) index + 1].target - 0.005 : 1e9;
        m[(size_t) index].target = juce::jlimit (lo, hi, target);
        setMarkers (clip, m, um);
    }

    //==============================================================================
    /** What listening for a clip's attacks needs: gathered on the message thread; the listening itself reads files only. */
    struct AttackSearch
    {
        a2m::ClipStream source;             // the clip's whole original file; for a reversed clip that is played, its part as it is heard
        std::vector<Marker> warp;
        double start = 0, from = 0, to = 0, speed = 1.0;        // the clip's start on the timeline, and its part of the file it plays
    };

    /** `forMarkers`: warp markers lie on the original file, which way round the clip plays it or not. */
    inline bool attackSearch (te::AudioClipBase& clip, AttackSearch& a, bool forMarkers = false)
    {
        const auto pos = clip.getPosition();
        a.start = pos.getStart().inSeconds();
        if (clip.getIsReversed() && ! forMarkers)
        {
            if (! a2m::ClipStream::of (clip, a.source)) return false;
            a.speed = a.source.speed;
            a.to = a.source.seconds();
            return true;
        }
        if (! a2m::ClipStream::ofFile (clip.edit.engine.getAudioFileFormatManager().readFormatManager, originalOf (clip), a.source)) return false;
        a.warp = markers (clip);
        a.speed = juce::jmax (0.001, clip.getSpeedRatio());
        a.from = pos.getOffset().inSeconds() * a.speed;
        a.to = a.from + pos.getLength().inSeconds() * a.speed;
        return true;
    }

    struct Attack { double source, edit; };         // where it is in the original file, and where it plays (seconds)

    /** The attacks of the part the clip shows, in order. `progress` (0 to 1) may return false to stop it; false then. */
    inline bool attacks (const AttackSearch& a, double minGapSeconds, std::vector<Attack>& out, std::function<bool (double)> progress = {})
    {
        out.clear();
        const auto w = a.source.watched (std::move (progress));
        std::vector<double> times;
        if (! a2m::onsets (w.source, a.source.sampleRate, minGapSeconds, times, w.keepGoing)) return false;
        for (auto t : times)
            if (const double plays = warpedTime (a.warp, t); plays >= a.from - 0.001 && plays <= a.to)
                out.push_back ({ t, a.start + (plays - a.from) / a.speed });
        return true;
    }

    /** Markers on these attacks (of the clip's original file). */
    inline int addMarkersAt (te::AudioClipBase& clip, const std::vector<Attack>& found)
    {
        int added = 0;
        for (auto& a : found) if (addMarker (clip, a.source) >= 0) ++added;
        return added;
    }

    /** Markers on the attacks of the clip's audio (from the original file). */
    inline int addMarkersAtTransients (te::AudioClipBase& clip, double minGapSeconds = 0.08)
    {
        AttackSearch a;
        std::vector<Attack> found;
        return attackSearch (clip, a, true) && attacks (a, minGapSeconds, found) ? addMarkersAt (clip, found) : 0;
    }

    /** Where the attacks of a clip's audio play on the timeline (seconds), in order: the detector the warp markers
        use, for the part the clip shows. Tab to Transient steps through these. */
    inline std::vector<double> attackTimes (te::AudioClipBase& clip, double minGapSeconds = 0.08)
    {
        AttackSearch a;
        std::vector<Attack> found;
        std::vector<double> out;
        if (attackSearch (clip, a) && attacks (a, minGapSeconds, found)) for (auto& x : found) out.push_back (x.edit);
        return out;
    }

    /** The attack after (or before) a time, from a list in order; nothing when there is none that way. */
    inline std::optional<double> attackFrom (const std::vector<double>& attacks, double from, bool forward)
    {
        const double eps = 0.0005;      // half a millisecond: the attack the cursor already stands on is not "next"
        if (forward) { for (auto t : attacks) if (t > from + eps) return t; }
        else for (auto it = attacks.rbegin(); it != attacks.rend(); ++it) if (*it < from - eps) return *it;
        return std::nullopt;
    }

    /** Moves every marker so its moment plays on the nearest grid line (audio quantise). */
    inline int quantiseMarkers (te::AudioClipBase& clip, double gridBeats, double strength = 1.0)
    {
        auto m = markers (clip);
        auto& ts = clip.edit.tempoSequence;
        const auto p = clip.getPosition();
        for (auto& x : m)
        {
            const double edit = p.getStart().inSeconds() + x.target - p.getOffset().inSeconds();
            const double beat = ts.toBeats (te::TimePosition::fromSeconds (edit)).inBeats();
            const double grid = ts.toTime (te::BeatPosition::fromBeats (std::round (beat / gridBeats) * gridBeats)).inSeconds();
            x.target += (grid - edit) * strength;
        }
        setMarkers (clip, m, &clip.edit.getUndoManager());
        return (int) m.size();
    }

    inline void removeMarker (te::AudioClipBase& clip, int index, juce::UndoManager* um = nullptr)
    {
        auto m = markers (clip);
        if (index >= 0 && index < (int) m.size()) m.erase (m.begin() + index);
        setMarkers (clip, m, um);
    }

    inline void clearWarp (te::AudioClipBase& clip)
    {
        auto& um = clip.edit.getUndoManager();
        if (clip.state.hasProperty (warpSourceProp))
        {
            clip.getSourceFileReference().setToFile (originalOf (clip), te::SourceFileReference::PathStyle::chooseBest, false);
            clip.state.removeProperty (warpSourceProp, &um);
        }
        clip.state.removeProperty (warpProp, &um);
        clip.state.removeProperty (warpPlayedProp, &um);
    }
}
