#pragma once
// Spectral editing: sound taken hold of by its pitch as well as its place in time. A region is a box or a stroke on the picture
// of the sound; what is in it is made louder or quieter, or healed: whatever stands out in it is brought down to what is around
// it. The recording is never changed. The clip keeps a list of regions, and plays a file made from the recording and the list.
//
//   Transparent until touched. The new file is the recording plus a difference: the short-time spectrum is taken apart only where
//   a region is, and only what the region changes is put back together and added. Outside a region's own time (and the edge of one
//   window on each side) every sample is the recording's own.
//
//   The list lives in the clip's state (TKSPECTRAL), so it saves, copies and undoes with the clip. The file follows the list: its
//   name is made of the recording and the list, so going back to an earlier list finds its file again. Keeper sees to that while
//   the session is open, whoever changed the list: the editor, Undo, or a script.
//
//   The regions lie in the recording's own time. A clip that is warped or reversed plays its recording through that: the regions
//   come first, and the warp is made again from what they leave. TimeMap says where in the recording a moment of the clip is.

#include <JuceHeader.h>
#include "../engine/Acoustics.h"
#include "../model/TempoWarp.h"

namespace te = tracktion;

namespace tonkori::notes { struct MadeFile; class Finder; }
namespace tonkori::layers { struct Layers; }

namespace tonkori::spectral
{
    // the lists a clip's file is made from, in the order they are heard: its layers (stems/LayerModel.h), its regions (here), its notes (notes/NoteModel.h)
    inline const juce::Identifier layersType ("TKLAYERS"), notesType ("TKNOTES");
    inline const juce::Identifier treeType ("TKSPECTRAL"), regionType ("REGION"), originalProp ("original"), offsetProp ("made"), gainProp ("gain"), healProp ("heal"), onProp ("on"),
                                  boxProp ("box"), strokeProp ("stroke"), widthProp ("width"), octavesProp ("octaves"), harmonicsProp ("harmonics"), featherProp ("feather"), softProp ("soft"),
                                  windowProp ("window");

    /** One thing done to the sound. Times are seconds of the file, frequencies Hz. */
    struct Region
    {
        double t0 = 0, t1 = 0, f0 = 0, f1 = 0;                       // a box; for a stroke, what it reaches
        std::vector<std::pair<double, double>> stroke;               // time and frequency of its points; empty: a box
        double width = 0.02, octaves = 0.25;                         // half a stroke's thickness, in time and in pitch
        double gainDb = -60.0;                                       // -120 and lower: nothing is left
        bool heal = false;                                           // instead of the gain
        int harmonics = 1;                                           // the box or stroke again at 2, 3... times its frequency
        double feather = 0.01, soft = 0.08;                          // its edge, in seconds and in octaves
        bool on = true;

        bool isStroke() const { return ! stroke.empty(); }

        /** How much of the point (t, f) is in it: 0 to 1, soft at the edge. */
        double at (double t, double f) const
        {
            double most = 0;
            for (int h = 1; h <= juce::jmax (1, harmonics); ++h)
            {
                const double x = f / h;
                if (h > 1 && x < f0 * 0.25) break;
                most = juce::jmax (most, isStroke() ? strokeAt (t, x) : boxAt (t, x, h));
                if (most >= 1.0) break;
            }
            return most;
        }

        /** The time outside of which nothing changes. */
        juce::Range<double> span() const { return { juce::jmax (0.0, t0 - feather), t1 + feather }; }

        /** After its points or thickness changed: what it reaches. */
        void measure()
        {
            if (! isStroke()) return;
            t0 = 1e18; t1 = -1e18; f0 = 1e18; f1 = 0;
            for (auto& [t, f] : stroke) { t0 = juce::jmin (t0, t - width); t1 = juce::jmax (t1, t + width); f0 = juce::jmin (f0, f * std::exp2 (-octaves)); f1 = juce::jmax (f1, f * std::exp2 (octaves)); }
            t0 = juce::jmax (0.0, t0);
        }

    private:
        static double smooth (double x) { x = juce::jlimit (0.0, 1.0, x); return x * x * (3.0 - 2.0 * x); }

        double boxAt (double t, double f, int h) const
        {
            const double inTime = feather <= 0 ? (t >= t0 && t <= t1 ? 1.0 : 0.0) : smooth ((t - t0) / feather + 1.0) * smooth ((t1 - t) / feather + 1.0);
            if (inTime <= 0) return 0;
            // from the bottom of hearing, or to the top of the band: no edge there
            const double edge = juce::jmax (1.0e-6, soft);
            const double low = f0 <= 0.5 ? 1.0 : f <= 0 ? 0.0 : smooth (std::log2 (f / f0) / edge + 1.0);
            const double high = f1 * h >= 1.0e6 ? 1.0 : f <= 0 ? 1.0 : smooth (std::log2 (f1 / f) / edge + 1.0);
            return inTime * low * high;
        }

        double strokeAt (double t, double f) const
        {
            if (f <= 0 || t < t0 - feather || t > t1 + feather) return 0;
            const double y = std::log2 (f);
            double nearest = 1e18;                                   // in units of the stroke's half thickness
            auto to = [&] (double at, double af, double bt, double bf)
            {
                const double ax = at / width, ay = std::log2 (af) / octaves, bx = bt / width, by = std::log2 (bf) / octaves, px = t / width, py = y / octaves;
                const double dx = bx - ax, dy = by - ay, l = dx * dx + dy * dy;
                const double k = l > 0 ? juce::jlimit (0.0, 1.0, ((px - ax) * dx + (py - ay) * dy) / l) : 0.0;
                nearest = juce::jmin (nearest, std::hypot (px - ax - k * dx, py - ay - k * dy));
            };
            if (stroke.size() == 1) to (stroke[0].first, stroke[0].second, stroke[0].first, stroke[0].second);
            for (size_t i = 1; i < stroke.size(); ++i) to (stroke[i - 1].first, stroke[i - 1].second, stroke[i].first, stroke[i].second);
            return smooth ((1.0 - nearest) / 0.35 + 0.0);           // whole in the middle, soft over its outer third
        }
    };

    //==============================================================================
    // The list, in the clip's state
    inline juce::ValueTree listOf (const te::Clip& c)              { return c.state.getChildWithName (treeType); }

    inline juce::ValueTree toState (const Region& r)
    {
        juce::ValueTree t (regionType);
        t.setProperty (boxProp, juce::String (r.t0, 6) + " " + juce::String (r.t1, 6) + " " + juce::String (r.f0, 3) + " " + juce::String (r.f1, 3), nullptr);
        if (r.isStroke())
        {
            juce::StringArray p;
            for (auto& [x, f] : r.stroke) p.add (juce::String (x, 5) + "," + juce::String (f, 2));
            t.setProperty (strokeProp, p.joinIntoString (" "), nullptr);
            t.setProperty (widthProp, r.width, nullptr).setProperty (octavesProp, r.octaves, nullptr);
        }
        if (r.heal) t.setProperty (healProp, true, nullptr); else t.setProperty (gainProp, r.gainDb, nullptr);
        if (r.harmonics > 1) t.setProperty (harmonicsProp, r.harmonics, nullptr);
        t.setProperty (featherProp, r.feather, nullptr).setProperty (softProp, r.soft, nullptr);
        if (! r.on) t.setProperty (onProp, false, nullptr);
        return t;
    }

    inline Region fromState (const juce::ValueTree& t)
    {
        Region r;
        const auto b = juce::StringArray::fromTokens (t[boxProp].toString(), " ", {});
        if (b.size() == 4) { r.t0 = b[0].getDoubleValue(); r.t1 = b[1].getDoubleValue(); r.f0 = b[2].getDoubleValue(); r.f1 = b[3].getDoubleValue(); }
        for (auto& p : juce::StringArray::fromTokens (t[strokeProp].toString(), " ", {}))
            if (const auto f = p.fromFirstOccurrenceOf (",", false, false).getDoubleValue(); f > 0) r.stroke.push_back ({ p.getDoubleValue(), f });
        r.width = juce::jlimit (0.0005, 10.0, (double) t.getProperty (widthProp, 0.02)); r.octaves = juce::jlimit (0.005, 5.0, (double) t.getProperty (octavesProp, 0.25));
        r.heal = t[healProp]; r.gainDb = juce::jlimit (-200.0, 48.0, (double) t.getProperty (gainProp, 0.0));
        r.harmonics = juce::jlimit (1, 64, (int) t.getProperty (harmonicsProp, 1));
        r.feather = juce::jlimit (0.0, 5.0, (double) t.getProperty (featherProp, 0.01)); r.soft = juce::jlimit (0.0, 5.0, (double) t.getProperty (softProp, 0.08));
        r.on = t.getProperty (onProp, true);
        if (r.isStroke()) r.measure();
        return r;
    }

    inline std::vector<Region> regions (const te::Clip& c)
    {
        std::vector<Region> v;
        for (auto t : listOf (c)) if (t.hasType (regionType)) v.push_back (fromState (t));
        return v;
    }

    /** Why a clip's spectrum cannot be edited, or empty. */
    inline juce::String whyNot (const te::AudioClipBase&)          { return {}; }

    inline bool isWarped (const te::AudioClipBase& c)              { return c.state.getProperty (tempo::warpProp).toString().isNotEmpty(); }

    /** The file at the beginning of what the clip plays: before its warp, when it has one. */
    inline juce::File beforeWarp (te::AudioClipBase& c)            { return tempo::originalOf (c); }

    /** Between the session's time and the recording's, for one clip as it is now: its place, its speed, its direction, its warp. */
    struct TimeMap
    {
        double start = 0, offset = 0, speed = 1, played = 0;       // `played`: the length of the file it plays, in seconds
        double origin = 0;                                           // where in the recording what is looked at begins (a layer's file): its times are from there
        bool reversed = false;
        std::vector<tempo::Marker> markers;

        explicit TimeMap (te::AudioClipBase& c)
        {
            const auto p = c.getPosition();
            start = p.getStart().inSeconds(); offset = p.getOffset().inSeconds();
            speed = juce::jmax (1.0e-6, c.getSpeedRatio());
            reversed = c.getIsReversed();
            if (isWarped (c)) markers = tempo::markers (c);
            if (reversed) played = te::AudioFile (c.edit.engine, c.getOriginalFile()).getLength();
        }

        double toRecording (double session) const   { return fromPlayed ((session - start + offset) * speed); }
        /** From a place in what the clip plays (seconds of it, in the direction it is played). */
        double fromPlayed (double t) const           { return tempo::sourceOfWarped (markers, reversed ? played - t : t) - origin; }
        double toSession (double recording) const
        {
            double t = tempo::warpedTime (markers, recording + origin);
            if (reversed) t = played - t;
            return t / speed + start - offset;
        }
    };

    inline bool hasLists (const te::Clip& c) { return c.state.getChildWithName (layersType).isValid() || c.state.getChildWithName (treeType).isValid() || c.state.getChildWithName (notesType).isValid(); }

    /** The recording the lists belong to, layers, regions and notes: the file the clip played before the first of any. */
    inline juce::File originalOf (te::AudioClipBase& c)
    {
        for (auto& type : { layersType, treeType, notesType })
            if (const auto list = c.state.getChildWithName (type); list.isValid() && list[originalProp].toString().isNotEmpty()) return te::SourceFileReference::findFileFromString (c.edit, list[originalProp].toString());
        return beforeWarp (c);
    }

    /** Whether the clip still plays what its lists say: it was not given another file since (by a process, say). */
    inline bool isCurrent (te::AudioClipBase& c)
    {
        const auto playing = beforeWarp (c);
        if (playing == originalOf (c)) return true;
        for (auto& type : { layersType, treeType, notesType })
            if (const auto list = c.state.getChildWithName (type); list.isValid() && playing.getFullPathName() == te::SourceFileReference::findFileFromString (c.edit, list[offsetProp].toString()).getFullPathName()) return true;
        return false;
    }

    /** What the clip's notes are made from: its recording with its layers and its regions. */
    inline juce::File underNotes (te::AudioClipBase& c)
    {
        if (! isCurrent (c)) return beforeWarp (c);
        for (auto& type : { treeType, layersType })
            if (const auto l = c.state.getChildWithName (type); l.isValid() && l[offsetProp].toString().isNotEmpty())
                if (const auto f = te::SourceFileReference::findFileFromString (c.edit, l[offsetProp].toString()); f.existsAsFile()) return f;
        return originalOf (c);
    }

    /** One of the clip's lists, made if it has none. A clip that was given another file since begins anew: what was done before is part of
        that file now. */
    inline juce::ValueTree makeListOf (te::AudioClipBase& c, const juce::Identifier& type, juce::UndoManager* um)
    {
        if (! isCurrent (c)) for (auto& t : { layersType, treeType, notesType }) if (auto old = c.state.getChildWithName (t); old.isValid()) c.state.removeChild (old, um);
        auto list = c.state.getChildWithName (type);
        if (! list.isValid())
        {
            list = juce::ValueTree (type);
            list.setProperty (originalProp, te::SourceFileReference::findPathFromFile (c.edit, originalOf (c), true), nullptr);
            c.state.appendChild (list, um);
        }
        return list;
    }
    inline juce::ValueTree makeList (te::AudioClipBase& c, juce::UndoManager* um) { return makeListOf (c, treeType, um); }

    inline juce::ValueTree add (te::AudioClipBase& c, const Region& r, juce::UndoManager* um)
    {
        auto list = makeList (c, um);
        auto t = toState (r);
        list.appendChild (t, um);
        return t;
    }

    //==============================================================================
    /** The length of the window the spectrum is taken with: longer tells pitches apart, shorter tells moments apart. */
    inline int windowFor (double rate, int choice)                 { return juce::nextPowerOfTwo ((int) (rate * (choice == 0 ? 0.02 : choice == 2 ? 0.17 : 0.08))); }   // time, both, pitch

    inline juce::String markOf (const juce::File& original, const std::vector<Region>& list, int window)
    {
        juce::String s = original.getFullPathName() + "|" + juce::String (original.getSize()) + "|" + juce::String (window);
        for (auto& r : list) if (r.on) s << "|" << toState (r).toXmlString (juce::XmlElement::TextFormat().singleLine());
        return juce::SHA256 (s.toUTF8()).toHexString().substring (0, 16);
    }

    /** Reads `n` samples of a channel from anywhere: silence before the file and after it. */
    using Reading = std::function<void (int channel, juce::int64 start, int n, double* into)>;

    /** What a list of regions adds to a recording. */
    class Difference
    {
    public:
        Difference (double sampleRate, int channelCount, juce::int64 totalLength, std::vector<Region> list, int windowLength, Reading r)
            : rate (sampleRate), channels (channelCount), length (totalLength), N (windowLength), hop (windowLength / 4), read (std::move (r)), fft (windowLength)
        {
            for (auto& x : list) if (x.on && x.t1 > x.t0) all.push_back (x);
            window.resize ((size_t) N);
            // the same window on the way in and out: at a hop of a quarter their squares add up to 1.5
            for (int i = 0; i < N; ++i) window[(size_t) i] = 0.5 - 0.5 * std::cos (2.0 * acoustics::pi * i / N);
            for (auto& x : all)
            {
                const auto s = x.span();
                spans.push_back ({ juce::jmax ((juce::int64) 0, (juce::int64) std::floor (s.getStart() * rate) - N), juce::jmin (length, (juce::int64) std::ceil (s.getEnd() * rate) + N) });
            }
            std::sort (spans.begin(), spans.end(), [] (auto& a, auto& b) { return a.getStart() < b.getStart(); });
            std::vector<juce::Range<juce::int64>> joined;
            for (auto& s : spans)
                if (! joined.empty() && s.getStart() <= joined.back().getEnd()) joined.back() = joined.back().getUnionWith (s); else joined.push_back (s);
            spans = joined;
        }

        /** Where anything changes, in samples: outside of these, nothing. */
        const std::vector<juce::Range<juce::int64>>& where() const { return spans; }

        /** Adds the difference to these samples of the recording, which begin at `start`. */
        void addTo (int channel, juce::int64 start, double* data, int n)
        {
            if (start < 0 || n <= 0) return;
            const int bins = N / 2 + 1;
            in.resize ((size_t) N); out.resize ((size_t) N); spec.resize ((size_t) bins); gain.resize ((size_t) bins);
            // every window that reaches these samples, on a grid that is the same wherever one begins
            for (juce::int64 k = (start - N) / hop - 1; k * hop < start + n; ++k)
            {
                const auto at = k * hop;
                if (at + N <= start) continue;
                const double t = (double) (at + N / 2) / rate;
                bool any = false;
                for (auto& r : all) any = any || r.span().expanded (0.5 * N / rate).contains (t);
                if (! any) continue;
                if (! multipliers (channel, at, t)) continue;
                fft.inverse (spec.data(), out.data());
                for (int i = 0; i < N; ++i)
                    if (const auto p = at + i - start; p >= 0 && p < n) data[p] += out[(size_t) i] * window[(size_t) i] / 1.5;
            }
        }

    private:
        const double rate;
        const int channels;
        const juce::int64 length;
        const int N, hop;
        Reading read;
        acoustics::Fft fft;
        std::vector<Region> all;
        std::vector<juce::Range<juce::int64>> spans;
        std::vector<double> window, in, out, gain;
        std::vector<acoustics::cd> spec;
        struct Around { std::vector<double> before, after; };
        std::map<std::pair<int, int>, Around> around;                // region and channel: the level of each pitch before and after it

        void spectrum (int channel, juce::int64 at)
        {
            read (channel, at, N, in.data());
            for (int i = 0; i < N; ++i) in[(size_t) i] *= window[(size_t) i];
            fft.forward (in.data(), spec.data());
        }

        const Around& levelsAround (int region, int channel)
        {
            auto& a = around[{ region, channel }];
            if (! a.before.empty()) return a;
            const int bins = N / 2 + 1, looks = 8;
            const auto keepSpec = spec;
            auto look = [&] (std::vector<double>& v, double from, int direction)
            {
                v.assign ((size_t) bins, 0.0);
                int seen = 0;
                for (int k = 0; k < looks; ++k)
                {
                    const auto at = (juce::int64) std::llround (from * rate) + direction * (juce::int64) (N / 2 + k * hop) - N / 2;
                    if (at < 0 || at + N > length) continue;
                    spectrum (channel, at);
                    for (int b = 0; b < bins; ++b) v[(size_t) b] += std::norm (spec[(size_t) b]);
                    ++seen;
                }
                for (auto& x : v) x = seen > 0 ? std::sqrt (x / seen) : -1.0;            // (nothing there: the start or the end of the file)
            };
            const auto& r = all[(size_t) region];
            look (a.before, r.t0 - r.feather, -1);
            look (a.after, r.t1 + r.feather, 1);
            for (int b = 0; b < bins; ++b)
            {
                auto &x = a.before[(size_t) b], &y = a.after[(size_t) b];
                if (x < 0) x = juce::jmax (0.0, y);
                if (y < 0) y = x;
            }
            spec = keepSpec;
            return a;
        }

        /** The spectrum at `at` times what the regions change of it, less one: in `spec`. False when nothing changes. */
        bool multipliers (int channel, juce::int64 at, double t)
        {
            const int bins = N / 2 + 1;
            std::fill (gain.begin(), gain.end(), 1.0);
            bool any = false, have = false;
            for (int i = 0; i < (int) all.size(); ++i)
            {
                const auto& r = all[(size_t) i];
                if (! r.span().contains (t)) continue;
                const double g = r.gainDb <= -120.0 ? 0.0 : std::pow (10.0, r.gainDb / 20.0);
                const Around* a = nullptr;
                for (int b = 0; b < bins; ++b)
                {
                    const double m = r.at (t, b * rate / N);
                    if (m <= 0) continue;
                    any = true;
                    if (! r.heal) { gain[(size_t) b] *= 1.0 + m * (g - 1.0); continue; }
                    if (a == nullptr) { if (! have) { spectrum (channel, at); have = true; } a = &levelsAround (i, channel); }
                    // what is around it, going from the one side to the other: what stands above that comes down to it
                    const double k = juce::jlimit (0.0, 1.0, (t - r.t0) / juce::jmax (1.0e-6, r.t1 - r.t0));
                    const double level = std::exp ((1.0 - k) * std::log (a->before[(size_t) b] + 1.0e-12) + k * std::log (a->after[(size_t) b] + 1.0e-12));
                    const double now = std::abs (spec[(size_t) b]);
                    const double h = now > level ? level / now : 1.0;
                    gain[(size_t) b] *= 1.0 + m * (h - 1.0);
                }
            }
            if (! any) return false;
            if (! have) spectrum (channel, at);
            for (int b = 0; b < bins; ++b) spec[(size_t) b] *= gain[(size_t) b] - 1.0;
            return true;
        }
    };

    //==============================================================================
    /** The recording with its regions, as a file: 32-bit float, so the recording's samples are in it as they are. Empty when it went
        well. `go` is told how far it is, and stops it with false. */
    juce::String render (const juce::File& original, const std::vector<Region>&, int windowChoice, const juce::File& to, juce::AudioFormatManager&, const std::function<bool (double)>& go);

    /** Where such files go: beside the session. */
    inline juce::File folderFor (te::Edit& e)
    {
        const auto f = e.editFileRetriever ? e.editFileRetriever() : juce::File();
        return (f != juce::File() ? f.getParentDirectory() : juce::File::getSpecialLocation (juce::File::tempDirectory)).getChildFile ("Spectral Edits");
    }

    /** Makes the file every clip's list asks for, off the message thread, and has the clip play it. */
    class Keeper : private juce::ValueTree::Listener, private juce::Timer
    {
    public:
        explicit Keeper (te::Edit&);
        ~Keeper() override;

        /** Waits until every clip plays what its list says (for the tests, and before a render). False if it takes longer. */
        bool finish (int timeoutMs);
        bool isWorking() const { return working || ! waiting.empty() || isTimerRunning(); }
        double progress() const { return done.load(); }

        /** What is in the session's recordings: their notes (for the dock, and for this). */
        notes::Finder& finder() { return *found; }

        std::function<void (te::Clip&)> onChanged;                   // the clip plays another file now
        std::function<void (const juce::String&)> onTrouble;

    private:
        struct Job
        {
            te::EditItemID clip;
            juce::File original;
            std::shared_ptr<const layers::Layers> layers;            // its layers, when any of them is not as it was
            juce::File mixed;                                        // and then the file with those
            juce::File base() const { return layers != nullptr ? mixed : original; }
            juce::File to;                                           // that with its regions; the same file when there are none
            std::vector<Region> list;
            int window = 1;
            juce::ValueTree notes;                                   // its notes, when any of them is edited: a copy of its own
            juce::File sung;                                         // and then the file with those
            juce::File last() const { return notes.isValid() ? sung : to; }
            tempo::WarpPlan warp;                                    // and then its warp, when it has one
        };
        te::Edit& edit;
        juce::ValueTree root;
        std::set<juce::String> changed;                              // the clips whose list changed
        std::map<juce::String, juce::File> undone;                   // the clips whose lists went: what each played before them
        std::map<juce::String, std::shared_ptr<notes::MadeFile>> sungBefore;   // each clip's file with its notes as it was made last, to make the next one from
        std::vector<juce::File> sungFiles;                           // all that were made here, the oldest first
        std::deque<Job> waiting;
        std::thread worker;
        std::atomic<bool> stop { false }, over { false };            // over: what is being made is not asked for any more
        te::EditItemID making;
        std::unique_ptr<notes::Finder> found;
        std::atomic<double> done { 0.0 };
        bool working = false;
        std::shared_ptr<bool> alive = std::make_shared<bool> (true);

        void note (juce::ValueTree);
        void timerCallback() override;
        void next();
        void want (te::AudioClipBase&, Job);
        Job jobFor (te::AudioClipBase&, const juce::File& original);
        void tidy();
        static bool isThere (const Job&);
        static juce::String markOfNow (te::AudioClipBase&, const juce::File& original);
        void play (te::AudioClipBase&, const Job&);
        void valueTreePropertyChanged (juce::ValueTree& t, const juce::Identifier&) override   { note (t); }
        static bool isList (const juce::ValueTree& t)                                          { return t.hasType (layersType) || t.hasType (treeType) || t.hasType (notesType); }
        static bool isPart (const juce::ValueTree& t)                                          { return isList (t) || isList (t.getParent()); }
        static bool isOfClip (const juce::ValueTree& t)                                        { return isList (t) && te::Clip::isClipState (t.getParent()); }      // (the notes of a layer are not)
        void valueTreeChildAdded (juce::ValueTree& p, juce::ValueTree& c) override             { note (isPart (c) ? p : c); }
        void valueTreeChildRemoved (juce::ValueTree& p, juce::ValueTree& c, int) override      { if (isList (c) || isList (p)) note (p, c); }       // (of a layer: a note of it, or all of them)
        void note (juce::ValueTree parent, juce::ValueTree removed);
    };
}
