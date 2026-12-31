#pragma once
// Audio to MIDI: melody (one voice, alone or over a band), harmony (chords, several voices) and drums (a whole kit).
// Two small networks do the listening (nets/Nets.h; Listening.h); what is here makes notes of what they hear. Mono audio is
// read a stretch at a time, so a clip of any length can be converted: what is kept of it is its pitch and a byte for each
// answer, a small record a frame. The app turns the results into a MIDI clip on a new instrument track.

#include "notes/NotesCore.h"
#include "midi/Listening.h"

namespace tonkori::a2m
{
    struct Event
    {
        double start = 0, end = 0;   // seconds from the start of the analysed audio
        int pitch = 60, velocity = 100;
    };

    enum class Kind { melody, harmony, drums };

    inline juce::String kindName (Kind k)
    {
        return k == Kind::melody ? "Melody" : k == Kind::harmony ? "Harmony" : "Drums";
    }

    //==============================================================================
    /** Short-time spectra of a stream, one frame after another, shared by the analysers. */
    struct Spectra
    {
        int size = 0, hop = 0, numFrames = 0, bins = 0;
        double fs = 48000;

        double binHz (double k) const    { return k * fs / size; }
        double frameTime (int f) const   { return ((double) f * hop + size * 0.5) / fs; }   // window centre

        /** The frames whose centres can lie between two times, a frame to spare each side. */
        juce::Range<int> framesIn (double t0, double t1) const
        {
            const auto at = [this] (double t) { return (t * fs - size * 0.5) / hop; };
            const int from = (int) juce::jlimit (0.0, (double) numFrames, std::floor (at (t0)) - 1.0);
            return { from, juce::jmax (from, (int) juce::jlimit (0.0, (double) numFrames, std::ceil (at (t1)) + 2.0)) };
        }

        Spectra (juce::int64 n, double sampleRate, int order, int hopSize)
            : size (1 << order), hop (hopSize), fs (sampleRate), fftOrder (order)
        {
            bins = size / 2 + 1;
            numFrames = n >= size ? (int) ((n - size) / hop + 1) : (n > 0 ? 1 : 0);
        }

        /** Gives each frame's magnitudes (linear, `bins` of them) in turn. False if stopped. */
        template <typename Frame>
        bool each (const tn::MonoSource& x, const tn::KeepGoing& keepGoing, Frame&& frame) const
        {
            juce::dsp::FFT fft (fftOrder);
            std::vector<float> win ((size_t) size), buf ((size_t) size * 2);
            for (int i = 0; i < size; ++i) win[(size_t) i] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) size);
            const int stretch = juce::jmax (1, 65536 / hop);
            std::vector<float> audio ((size_t) (stretch - 1) * (size_t) hop + (size_t) size);
            for (int from = 0; from < numFrames; from += stretch)
            {
                if (keepGoing && ! keepGoing()) return false;
                const int count = juce::jmin (stretch, numFrames - from);
                x.read ((juce::int64) from * hop, (count - 1) * hop + size, audio.data());
                for (int f = 0; f < count; ++f)
                {
                    const auto* a = audio.data() + (size_t) f * (size_t) hop;
                    for (int i = 0; i < size; ++i) buf[(size_t) i] = a[i] * win[(size_t) i];
                    std::fill (buf.begin() + size, buf.end(), 0.0f);
                    fft.performFrequencyOnlyForwardTransform (buf.data(), true);
                    frame (from + f, buf.data());
                }
            }
            return true;
        }

    private:
        int fftOrder;
    };

    /** Onset times (seconds) from positive spectral flux, with an adaptive threshold. False if stopped. */
    inline bool onsets (const tn::MonoSource& x, double fs, double minGapSeconds, std::vector<double>& out, const tn::KeepGoing& keepGoing = {})
    {
        out.clear();
        const Spectra s (x.length, fs, fs > 60000 ? 12 : 11, fs > 60000 ? 512 : 256);
        std::vector<float> flux ((size_t) s.numFrames, 0.0f);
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
                if (f > 0) flux[(size_t) f] = (float) sum;
            })) return false;
        float peak = 0;
        for (auto v : flux) peak = juce::jmax (peak, v);
        if (peak <= 0) return true;
        const int w = 16;
        double last = -1e9;
        for (int f = 1; f + 1 < s.numFrames; ++f)
        {
            const float v = flux[(size_t) f];
            if (v < flux[(size_t) f - 1] || v < flux[(size_t) f + 1]) continue;
            double mean = 0; int c = 0;
            for (int j = juce::jmax (0, f - w); j <= juce::jmin (s.numFrames - 1, f + w); ++j) { mean += flux[(size_t) j]; ++c; }
            mean /= juce::jmax (1, c);
            if (v < 0.12f * peak || v < 1.5 * mean) continue;
            const double t = (double) f * s.hop / fs + s.size * 0.75 / fs;   // flux peaks as the attack crosses the window's rising slope
            if (t - last < minGapSeconds) continue;
            out.push_back (juce::jmax (0.0, t));
            last = t;
        }
        return true;
    }

    /** Told how far the work has come (0..1), about five times a second or more; answers whether to go on. */
    using Going = std::function<bool (double)>;

    inline tn::KeepGoing asking (const Going& g, double at = 0.0) { return g ? tn::KeepGoing ([&g, at] { return g (at); }) : tn::KeepGoing(); }
    inline Going within (const Going& g, double from, double to) { return g ? Going ([&g, from, to] (double p) { return g (from + p * (to - from)); }) : Going(); }

    //==============================================================================
    /** What the note finder heard, frame by frame: a byte for each key's chance that a note starts, sounds, ends, is the
        lead, and for how hard it was struck; and how loud each key was, and everything. */
    struct Heard
    {
        static constexpr int keys = nets::Notes::keys, lowest = 21;
        enum What { starts, sounds, ends, hard, lead, whats };
        static constexpr double frameSeconds = 0.02;
        int frames = 0;
        std::vector<std::uint8_t> v;
        std::vector<std::uint8_t> loud;                   // keys + 1 a frame, from -30 dB in steps of 0.4

        std::uint8_t byte (int frame, int key, What w) const { return v[((size_t) frame * keys + (size_t) key) * whats + (size_t) w]; }
        /** The most that a key (or, for key 88, everything) comes to in some frames, in dB. */
        float loudest (int from, int to, int key) const
        {
            std::uint8_t most = 0;
            for (int f = juce::jmax (0, from); f < juce::jmin (frames, to); ++f) most = juce::jmax (most, loud[(size_t) f * (keys + 1) + (size_t) key]);
            return 0.4f * (float) most - 30.0f;
        }
        /** 0..1; 0 outside the clip. */
        float at (int frame, int key, What w) const { return frame >= 0 && frame < frames && key >= 0 && key < keys ? (float) byte (frame, key, w) / 255.0f : 0.0f; }
    };

    /** The whole clip past the note finder. `heard` (0..1) is asked about five times a second whether to go on. */
    inline bool hearNotes (const tn::MonoSource& x, double fs, Heard& h, const Going& heard = {}, const nets::Notes& net = nets::Notes::shared())
    {
        h = {};
        float level = 0;
        if (! loudness (x, fs, level, asking (heard))) return false;
        if (level <= 0 || ! net.ok()) return true;
        h.v.reserve ((size_t) ((double) x.length / fs / Heard::frameSeconds + 2) * Heard::keys * Heard::whats);
        h.loud.reserve (h.v.capacity() / Heard::whats + 1);
        std::array<float, Heard::keys + 1> dB {};
        const bool done = listen (x, fs, false, 0.6f / level, nets::Notes::bands * nets::Notes::views, Heard::keys * Heard::whats,
            [&] (const float* in, int n, float* out) { net.hear (in, n, out); },
            [&] (int, const float* a, const float* given)
            {
                ++h.frames;
                Ear::loudness (given, dB);
                for (auto d : dB) h.loud.push_back ((std::uint8_t) std::lround (juce::jlimit (0.0f, 255.0f, (d + 30.0f) * 2.5f)));
                for (int i = 0; i < Heard::keys * Heard::whats; ++i) h.v.push_back ((std::uint8_t) std::lround (juce::jlimit (0.0f, 1.0f, a[i]) * 255.0f));
            }, heard);
        return done;
    }

    /** Where between frames a peak stands. The networks learnt each start as a triangle two frames wide on each side. */
    inline double peakBetween (float before, float here, float after)
    {
        const float low = juce::jmin (before, after), a = here - low, b = juce::jmax (before, after) - low;
        return a > 1.0e-4f ? (after > before ? 0.5 : -0.5) * (double) juce::jlimit (0.0f, 1.0f, b / a) : 0.0;
    }

    /** How sure the note finder must be. */
    struct NoteRules
    {
        float start = 0.31f;            // a start at least this likely begins a note
        float weakStart = 0.42f;        // or one this likely, where the key then sounds for sure (a pad, a bow)
        float again = 0.46f;            // what it takes to strike a key that is still sounding
        float held = 0.16f;             // and how much more, where it has not faded at all and no end was heard
        float above = 0.035f;            // how much surer an octave, a twelfth or two octaves over a note struck with it must be
        float plain = 0.70f;            // how sure one must be that is no louder than the harmonics of such a note on either side of it (5 dB over them)
        float sure = 0.22f;             // sounding for sure
        float on = 0.62f;               // still sounding
        float end = 0.65f;              // an end this likely, with the key fading, ends it
        double shortest = 0.045, forgive = 0.03;          // seconds
        int lowKey = 0, highKey = Heard::keys - 1;
    };

    /** Lets each key go before it is struck again (or, in a line, each note before the next): a MIDI note's end is only "this
        key up", and one that came after the next start would cut that next note short. The notes are in order of start. */
    inline void letGo (std::vector<Event>& notes, bool line = false)
    {
        std::array<int, 128> last;
        last.fill (-1);
        for (size_t i = 0; i < notes.size(); ++i)
        {
            auto& before = last[(size_t) (line ? 0 : juce::jlimit (0, 127, notes[i].pitch))];
            if (before >= 0)
            {
                auto& b = notes[(size_t) before];
                b.end = juce::jmin (b.end, juce::jmax (b.start, notes[i].start - 0.002));
            }
            before = (int) i;
        }
    }

    /** Puts notes in order, and gives those struck together one start, and those let go together one end: what parts them by
        less than `within` seconds (an end: one frame) is how closely it can be heard, not how it was played. */
    inline void together (std::vector<Event>& notes, double within = 0.016)
    {
        const auto inOrder = [] (const Event& p, const Event& q) { return p.start != q.start ? p.start < q.start : p.pitch < q.pitch; };
        std::sort (notes.begin(), notes.end(), inOrder);
        for (size_t i = 0; i < notes.size();)
        {
            size_t j = i;
            double sum = 0;
            while (j < notes.size() && notes[j].start - notes[i].start < within) sum += notes[j++].start;
            const double at = sum / (double) (j - i);
            for (; i < j; ++i) notes[i].start = juce::jmin (at, notes[i].end - 0.01);
        }
        std::sort (notes.begin(), notes.end(), [] (const Event& p, const Event& q) { return p.end > q.end; });
        for (size_t i = 0, last = 0; i < notes.size(); ++i)
        {
            if (notes[last].end - notes[i].end > 1.25 * Heard::frameSeconds) last = i;
            notes[i].end = notes[last].end;
        }
        std::sort (notes.begin(), notes.end(), inOrder);
        letGo (notes);
    }

    /** How hard each key was struck. The networks hear when, and hardly how hard; the recording itself says it: by how loud
        the key's own harmonics are just after the start, and everything with them, a high key and a low one sounding softer
        for the same touch. (Fitted by tools/midi-training/touch.py on sampled instruments; on real pianos it follows the player's touch at 0.77, where the
        network's own answer does at 0.30.) What stands is each note against the rest of its clip. */
    inline void touch (const Heard& h, std::vector<Event>& notes)
    {
        if (h.loud.empty() || notes.empty()) return;
        std::vector<double> hard;
        double sum = 0;
        for (auto& e : notes)
        {
            const int f = (int) std::lround (e.start / Heard::frameSeconds);
            const double from60 = e.pitch - 60;
            hard.push_back (0.37 * from60 + 0.0175 * from60 * from60 + 1.58 * h.loudest (f + 1, f + 6, e.pitch - Heard::lowest) + 0.61 * h.loudest (f, f + 6, Heard::keys));
            sum += hard.back();
        }
        const double usual = sum / (double) hard.size();
        for (size_t i = 0; i < notes.size(); ++i) notes[i].velocity = juce::jlimit (12, 127, (int) std::lround (76.0 + hard[i] - usual));
    }

    /** The notes of what was heard: each start that is sure enough, held for as long as its key goes on sounding. */
    inline void notesOf (const Heard& h, std::vector<Event>& out, NoteRules r = {}, Heard::What sounding = Heard::sounds)
    {
        out.clear();
        const auto forgive = juce::jmax (1, (int) std::lround (r.forgive / Heard::frameSeconds));
        const double total = h.frames * Heard::frameSeconds;
        for (int k = r.lowKey; k <= r.highKey; ++k)
        {
            Event note;
            bool open = false;
            int quiet = 0, last = 0, from = 0;
            const auto close = [&] (double end)
            {
                note.end = juce::jlimit (note.start, total, end);
                if (note.end - note.start >= r.shortest) out.push_back (note);
                open = false;
            };
            const auto begin = [&] (int f, double at)
            {
                float hard = 0;
                for (int j = f - 1; j <= f + 1; ++j) hard = juce::jmax (hard, h.at (j, k, Heard::hard));
                note = {};
                note.pitch = Heard::lowest + k;
                note.start = juce::jmax (0.0, at * Heard::frameSeconds);
                note.velocity = juce::jlimit (12, 127, (int) std::lround (127.0 * hard));
                open = true;
                quiet = 0; last = from = f;
            };
            for (int f = 0; f < h.frames; ++f)
            {
                const float s = h.at (f, k, Heard::starts), b = h.at (f - 1, k, Heard::starts), a = h.at (f + 1, k, Heard::starts), now = h.at (f, k, sounding);
                if (s >= r.weakStart && s >= b && s > a && (! open || f - from >= 2))
                {
                    // does the key sound after it?
                    float most = 0, held = 0;
                    for (int j = f; j < f + 6; ++j) { const float v = h.at (j, k, sounding); most = juce::jmax (most, v); held += v / 6.0f; }
                    // over a note struck at the same moment, its harmonics may be all there is
                    float below = 0;
                    for (int away : { 12, 19, 24 })
                        for (int j = f - 1; j <= f + 1; ++j) below = juce::jmax (below, h.at (j, k - away, Heard::starts));
                    bool harmonic = false;                        // its own harmonics would stand out from the lower note's
                    if (! h.loud.empty())
                        for (auto& [away, under, over] : { std::array<int, 3> { 19, 12, 24 }, { 24, 19, 28 }, { 28, 24, 31 }, { 31, 28, 34 }, { 34, 31, 36 }, { 36, 34, 38 } })
                            if (k >= away && k - away + over < Heard::keys && juce::jmax (h.at (f - 1, k - away, Heard::starts), h.at (f, k - away, Heard::starts), h.at (f + 1, k - away, Heard::starts)) > 0.5f)
                                harmonic = harmonic || h.loudest (f + 1, f + 6, k) < 5.0f + 0.5f * (h.loudest (f + 1, f + 6, k - away + under) + h.loudest (f + 1, f + 6, k - away + over));
                    float faded = 0;                              // 0: as strong as ever just before; 1: gone, or an end was heard
                    if (open) for (int j = f - 4; j <= f; ++j) faded = juce::jmax (faded, 1.0f - h.at (j, k, sounding), h.at (j, k, Heard::ends));
                    const float usual = (open ? juce::jmax (r.start, r.again + r.held * (1.0f - faded)) : r.start) + r.above * below;
                    const float need = harmonic ? juce::jmax (usual, r.plain) : usual;
                    const bool begins = s >= need ? most >= r.on : (! open && ! harmonic && held >= r.sure + 0.5f * r.above * below);
                    if (begins)
                    {
                        const double at = f + peakBetween (b, s, a);
                        if (open) close (at * Heard::frameSeconds - 0.002);
                        begin (f, at);
                        continue;
                    }
                }
                if (! open) continue;
                if (now >= r.on) { quiet = 0; last = f; }
                else ++quiet;
                const bool ended = f - from >= 2 && h.at (f, k, Heard::ends) >= r.end && h.at (f + 2, k, sounding) < r.sure && h.at (f + 3, k, sounding) < h.at (f - 2, k, sounding);
                if (ended) close ((f + 0.5) * Heard::frameSeconds);
                else if (quiet > forgive) close ((last + 1) * Heard::frameSeconds);
            }
            if (open) close ((last + 1) * Heard::frameSeconds);
        }
        touch (h, out);
        together (out);
    }

    /** Several voices: every note of a chord, a piano, a guitar, strings or a band. With `maxVoices`, no more than that at
        once: where more sound, the hardest struck are kept. */
    inline void harmonyFrom (const Heard& h, std::vector<Event>& out, int maxVoices = 0)
    {
        notesOf (h, out);
        if (maxVoices <= 0) return;
        std::vector<Event> kept;
        for (auto& e : out)
        {
            std::vector<size_t> with;
            for (size_t i = kept.size(); i-- > 0 && kept[i].start > e.start - 30.0;) if (kept[i].end > e.start + 0.02) with.push_back (i);
            if ((int) with.size() >= maxVoices)
            {
                const auto softest = *std::min_element (with.begin(), with.end(), [&] (size_t a, size_t b) { return kept[a].velocity < kept[b].velocity; });
                if (kept[softest].velocity >= e.velocity) continue;
                if (e.start - kept[softest].start < 0.05) kept.erase (kept.begin() + (std::ptrdiff_t) softest);
                else kept[softest].end = e.start;
            }
            kept.push_back (e);
        }
        out = std::move (kept);
    }

    inline bool harmony (const tn::MonoSource& x, double fs, std::vector<Event>& out, const Going& going = {}, int maxVoices = 0)
    {
        Heard h;
        out.clear();
        if (! hearNotes (x, fs, h, going)) return false;
        harmonyFrom (h, out, maxVoices);
        return true;
    }

    //==============================================================================
    /*  One line. Two witnesses follow it: the pitch tracker (NotesCore.h: exact, but only for a voice alone) and the note
        finder's lead (for a voice over a band). Which to believe is asked of the clip itself (`alone`).

        The line is then the cheapest way through the clip, over all keys at once (Viterbi): a frame costs what its pitch
        is away from the key, however far off a slide or a wide vibrato takes it only so much, and every change of note
        costs as much as several wrong frames. So a slide between two notes stays two notes, vibrato stays one, and a
        single misheard octave is passed over. */
    struct LineRules
    {
        double change = 7.5;            // what a new note costs
        double spread = 0.95;           // semitones: how far a held note wanders at no great cost
        double most = 0.8;              // the most one frame can cost a note
        double silence = 1.5;           // a sounding frame left out of the line
        double unsure = 6.2;            // a note held through a frame with no pitch
        double strange = 0.05;          // a note outside the key the line is clearly in, for each frame
        double shortest = 0.06;        // seconds
        double trust = 0.76;             // a key the note finder does not hear, for each frame
        double hint = 0.885;             // how much of a change's cost the note finder's word on a start takes away
        double strike = 0.35;           // a start this likely inside a held note strikes it again
    };

    /** A line as notes, one for each step of `seconds`: `cost (step, key)` for keys 0..127, `rest (step)` for silence. False if stopped. */
    template <typename Cost, typename Rest, typename Change>
    inline bool cheapestLine (int steps, Cost&& cost, Rest&& rest, Change&& change, std::vector<std::int8_t>& line, const tn::KeepGoing& keepGoing)
    {
        constexpr int low = Heard::lowest, keys = Heard::keys, silent = keys, states = keys + 1;
        line.assign ((size_t) steps, (std::int8_t) -1);
        std::vector<std::int8_t> from ((size_t) steps * states);
        std::array<double, states> now {}, next {};
        for (int s = 0; s < steps; ++s)
        {
            if ((s & 1023) == 0 && keepGoing && ! keepGoing()) return false;
            int best = 0;
            for (int k = 1; k < states; ++k) if (now[(size_t) k] < now[(size_t) best]) best = k;
            const double floor = now[(size_t) best];
            for (int k = 0; k < states; ++k)
            {
                const double stay = now[(size_t) k] - floor, move = k == silent ? change (s, -1) : change (s, low + k);
                const bool moves = move < stay;
                next[(size_t) k] = (moves ? move : stay) + (k == silent ? rest (s) : cost (s, low + k));
                from[(size_t) s * states + (size_t) k] = (std::int8_t) (moves ? best : k);
            }
            now = next;
        }
        int k = (int) (std::min_element (now.begin(), now.end()) - now.begin());
        for (int s = steps; --s >= 0;)
        {
            line[(size_t) s] = k == silent ? (std::int8_t) -1 : (std::int8_t) (low + k);
            k = from[(size_t) s * states + (size_t) k];
        }
        return true;
    }

    /** Which notes a line's key holds, when it clearly has one: a bit for each pitch class, or all twelve. */
    inline int keyOf (const std::vector<std::int8_t>& line)
    {
        std::array<double, 12> held {};
        double all = 0;
        for (auto n : line) if (n >= 0) { held[(size_t) (n % 12)] += 1; all += 1; }
        if (all < 1) return 0xfff;
        int best = 0; double most = 0;
        for (int root = 0; root < 12; ++root)
        {
            double in = 0; int mask = 0;
            for (int step : { 0, 2, 4, 5, 7, 9, 11 }) { in += held[(size_t) ((root + step) % 12)]; mask |= 1 << ((root + step) % 12); }
            if (in > most) { most = in; best = mask; }
        }
        return most > 0.86 * all ? best : 0xfff;
    }

    /** How much of what sounds in a clip is one voice alone (0..1), by the pitch tracker's own certainty. */
    inline double alone (const tn::Analysis& a)
    {
        float loudest = -120.0f;
        for (auto& f : a.frames) loudest = juce::jmax (loudest, f.levelDb);
        int sounding = 0, sure = 0;
        for (auto& f : a.frames) if (f.levelDb > loudest - 26.0f) { ++sounding; if (f.midi > 0 && f.confidence > 0.86f) ++sure; }
        return sounding > 0 ? (double) sure / sounding : 0.0;
    }

    /** Whether a clip is one voice, by both witnesses: how often two keys sound at once, and how sure the pitch tracker is.
        (Measured on 60 lines and 38 bands, pianos and guitars: the two lie well apart.) */
    inline bool oneVoice (const tn::Analysis& a, const Heard& h)
    {
        int any = 0, two = 0;
        for (int f = 0; f < h.frames; ++f)
        {
            int n = 0;
            for (int k = 0; k < Heard::keys; ++k) n += h.byte (f, k, Heard::sounds) > 127 ? 1 : 0;
            any += n > 0 ? 1 : 0;
            two += n > 1 ? 1 : 0;
        }
        return any == 0 || (double) two / any - (alone (a) - 0.6) < 0.5;
    }

    /** A voice alone: the pitch tracker's line, with the note finder's word on where a note is struck again. */
    inline bool lineAlone (const tn::Analysis& a, const Heard* h, std::vector<Event>& out, const tn::KeepGoing& keepGoing = {}, LineRules r = {})
    {
        out.clear();
        const int each = juce::jmax (1, (int) std::lround (0.01 * a.sampleRate / tn::hop)), steps = (int) a.frames.size() / each;
        if (steps < 3) return true;
        const double seconds = each * tn::hop / a.sampleRate, first = tn::window * 0.5 / a.sampleRate;
        struct Step { float midi = 0, sure = 0, level = -120, fine = -120; };
        std::vector<Step> x ((size_t) steps);
        float loudest = -120.0f;
        for (int s = 0; s < steps; ++s)
        {
            auto& t = x[(size_t) s];
            int n = 0;
            for (int i = s * each; i < (s + 1) * each; ++i)
            {
                const auto& f = a.frames[(size_t) i];
                if (f.midi > 0) { if (n++ == 0 || f.confidence > t.sure) { t.midi = f.midi; t.sure = f.confidence; } }
                t.level = juce::jmax (t.level, f.levelDb);
                t.fine = i == s * each ? f.fineDb : juce::jmin (t.fine, f.fineDb);
            }
            loudest = juce::jmax (loudest, t.level);
        }
        for (auto& t : x) if (t.level < loudest - 45.0f) t.midi = 0;

        // the player's tuning: how far from the piano's keys the steady pitches lie, all told
        double re = 0, im = 0;
        for (int s = 1; s + 1 < steps; ++s)
            if (x[(size_t) s].midi > 0 && std::abs (x[(size_t) s].midi - x[(size_t) s - 1].midi) < 0.1f && std::abs (x[(size_t) s].midi - x[(size_t) s + 1].midi) < 0.1f)
            {
                const double p = juce::MathConstants<double>::twoPi * x[(size_t) s].midi;
                re += std::cos (p); im += std::sin (p);
            }
        const double tuning = re != 0 || im != 0 ? std::atan2 (im, re) / juce::MathConstants<double>::twoPi : 0.0;

        const auto heardAt = [&] (int s, int note, Heard::What w) { return h == nullptr ? 0.0f : h->at ((int) std::lround ((first + s * seconds) / Heard::frameSeconds), note - Heard::lowest, w); };
        std::vector<std::int8_t> line;
        int key = 0xfff;
        for (int pass = 0; pass < 2; ++pass)
        {
            const auto cost = [&] (int s, int note)
            {
                const auto& t = x[(size_t) s];
                const double odd = ((key >> (note % 12)) & 1 ? 0.0 : r.strange) + (h != nullptr ? r.trust * (1.0 - (double) heardAt (s, note, Heard::sounds)) : 0.0);
                if (t.midi <= 0) return r.unsure + odd;
                const double d = (t.midi - tuning - note) / r.spread;
                return juce::jmin (r.most, 0.5 * d * d) + odd;
            };
            const auto rest = [&] (int s) { return x[(size_t) s].midi > 0 ? r.silence : 0.15; };
            const auto change = [&] (int s, int note) { return note < 0 ? r.change * 0.35 : r.change * (1.0 - r.hint * (double) juce::jmax (heardAt (s, note, Heard::starts), heardAt (s + 1, note, Heard::starts))); };
            if (! cheapestLine (steps, cost, rest, change, line, keepGoing)) return false;
            if (pass == 0 && (key = keyOf (line)) == 0xfff) break;
        }

        // notes: runs of one key, cut where it is struck, bowed or sung again
        const int shortest = juce::jmax (2, (int) std::lround (r.shortest / seconds)), look = juce::jmax (2, (int) std::lround (0.04 / seconds));
        for (int s = 0; s < steps;)
        {
            if (line[(size_t) s] < 0) { ++s; continue; }
            const int note = line[(size_t) s];
            int e = s;
            while (e < steps && line[(size_t) e] == note) ++e;
            // its ends are where it is heard
            int b = s, z = e;
            while (b < z && x[(size_t) b].midi <= 0) ++b;
            while (z > b && x[(size_t) z - 1].midi <= 0) --z;
            std::vector<int> cuts { b };
            for (int q = b + shortest; q + shortest <= z; ++q)
            {
                if (q - cuts.back() < 2 * shortest) continue;
                const auto level = [&] (int i) { return x[(size_t) juce::jlimit (0, steps - 1, i)].fine; };
                float before = -200, after = -200, low = 200;
                for (int i = q - 2 * look; i < q; ++i) { before = juce::jmax (before, level (i)); }
                for (int i = q; i <= q + 2 * look; ++i) after = juce::jmax (after, level (i));
                for (int i = q - look / 2; i <= q + look / 2; ++i) low = juce::jmin (low, level (i));
                const bool dip = level (q) <= level (q - 1) && level (q) < level (q + 1) && before - low >= 8.0f && after - low >= 8.0f;
                const bool jump = level (q + 1) - level (q - look) > 9.0f && level (q + 1) - level (q - 1) > 3.0f;
                float struck = 0, near = 0;
                for (int i = q - 1; i <= q + 1; ++i) struck = juce::jmax (struck, heardAt (i, note, Heard::starts));
                for (int i = q - 3; i <= q + 3; ++i) near = juce::jmax (near, heardAt (i, note, Heard::starts));
                const bool again = struck >= (float) r.strike && struck >= near;
                if (dip || jump || again) cuts.push_back (q);
            }
            cuts.push_back (z);
            for (size_t c = 0; c + 1 < cuts.size(); ++c)
            {
                if (cuts[c + 1] - cuts[c] < shortest) continue;
                Event ev;
                ev.pitch = note;
                ev.start = juce::jmax (0.0, first + (cuts[c] - 0.5) * seconds);
                ev.end = first + (cuts[c + 1] - 0.5) * seconds;
                float peak = -120;
                for (int i = cuts[c]; i < cuts[c + 1]; ++i) peak = juce::jmax (peak, x[(size_t) i].level);
                ev.velocity = juce::jlimit (12, 127, (int) std::lround (127.0 * (1.0 + juce::jlimit (-48.0, 0.0, (double) (peak - loudest) - 1.0) / 48.0)));
                out.push_back (ev);
            }
            s = e;
        }
        return true;
    }

    /** The same for a lead over a band, by the note finder alone. */
    struct LeadRules
    {
        double change = 3.0, hint = 0.93;        // what a new note costs, and how much of it a start heard there takes away
        double leave = 3.0;                     // what falling silent costs
        double rest = 1.7;                      // how much the lead being heard speaks against silence
        double faint = 0.02;                    // no chance counts as less than this
        double heard = 0.03;                    // how much it counts that the key sounds at all
        double shortest = 0.06;                 // seconds
    };

    /** The lead over a band: the note finder's lead, one key at a time. */
    inline bool lineOver (const Heard& h, std::vector<Event>& out, const tn::KeepGoing& keepGoing = {}, LeadRules r = {})
    {
        out.clear();
        const auto cost = [&] (int f, int note)
        {
            const int k = note - Heard::lowest;
            return -std::log (juce::jmax (r.faint, (double) h.at (f, k, Heard::lead))) - r.heard * std::log (juce::jmax (r.faint, (double) h.at (f, k, Heard::sounds)));
        };
        const auto rest = [&] (int f)
        {
            float most = 0;
            for (int k = 0; k < Heard::keys; ++k) most = juce::jmax (most, h.at (f, k, Heard::lead));
            return -std::log (juce::jmax (r.faint, 1.0 - (double) most)) * r.rest + 0.1;
        };
        const auto change = [&] (int f, int note)
        {
            if (note < 0) return r.leave;
            const float s = juce::jmax (h.at (f, note - Heard::lowest, Heard::starts), h.at (f + 1, note - Heard::lowest, Heard::starts));
            return r.change * (1.0 - r.hint * (double) s);
        };
        std::vector<std::int8_t> line;
        if (! cheapestLine (h.frames, cost, rest, change, line, keepGoing)) return false;
        for (int f = 0; f < h.frames;)
        {
            if (line[(size_t) f] < 0) { ++f; continue; }
            const int note = line[(size_t) f], k = note - Heard::lowest;
            int e = f;
            while (e < h.frames && line[(size_t) e] == note) ++e;
            // its start is the nearest the note finder heard, and it is cut where it is struck again
            std::vector<double> cuts;
            for (int q = f - 3; q < e; ++q)
            {
                const float s = h.at (q, k, Heard::starts), b = h.at (q - 1, k, Heard::starts), a = h.at (q + 1, k, Heard::starts);
                if (s < (q <= f + 3 ? 0.15f : 0.4f) || s < b || s <= a) continue;
                const double at = q + peakBetween (b, s, a);
                if (cuts.empty() || at - cuts.back() > 2.5) cuts.push_back (at);
            }
            if (cuts.empty() || cuts.front() > f + 3) cuts.insert (cuts.begin(), (double) f - 0.5);
            cuts.push_back (e - 0.5);
            for (size_t c = 0; c + 1 < cuts.size(); ++c)
            {
                Event ev;
                ev.pitch = note;
                ev.start = juce::jmax (0.0, cuts[c] * Heard::frameSeconds);
                ev.end = cuts[c + 1] * Heard::frameSeconds;
                float hard = 0;
                for (int q = (int) cuts[c] - 1; q <= (int) cuts[c] + 2; ++q) hard = juce::jmax (hard, h.at (q, k, Heard::hard));
                ev.velocity = juce::jlimit (12, 127, (int) std::lround (127.0f * (hard > 0.05f ? hard : 0.6f)));
                if (ev.end - ev.start >= r.shortest) out.push_back (ev);
            }
            f = e;
        }
        touch (h, out);
        std::sort (out.begin(), out.end(), [] (const Event& p, const Event& q) { return p.start < q.start; });
        letGo (out, true);
        return true;
    }

    /** One voice: alone, or over a band. */
    inline bool melody (const tn::MonoSource& x, double fs, std::vector<Event>& out, const Going& going = {})
    {
        out.clear();
        tn::Analysis a;
        Heard h;
        {
            Crew crew;
            double at = 0;
            const tn::MonoSource watched { x.length, [&] (juce::int64 start, int n, float* to) { x.read (start, n, to); at = 0.3 * juce::jlimit (0.0, 1.0, (double) (start + n) / (double) juce::jmax ((juce::int64) 1, x.length)); } };
            if (! tn::trackPitch (watched, fs, a, going ? tn::KeepGoing ([&] { return going (at); }) : tn::KeepGoing(), &crew)) return false;
        }
        if (! hearNotes (x, fs, h, within (going, 0.3, 0.97))) return false;
        const auto last = asking (going, 0.98);
        return oneVoice (a, h) ? lineAlone (a, h.frames > 0 ? &h : nullptr, out, last) : lineOver (h, out, last);
    }

    //==============================================================================
    /** The kit, in the order the drum finder answers, and the key each part is written on (General MIDI's). */
    enum Drum { kick, snare, stick, clap, closedHat, openHat, pedalHat, lowTom, midTom, highTom, crash, ride, drumKinds };

    struct DrumSettings { std::array<int, drumKinds> key { 36, 38, 37, 39, 42, 46, 44, 43, 47, 50, 49, 51 }; };

    inline const char* drumName (int d)
    {
        static const char* names[] = { "Kick", "Snare", "Side stick", "Clap", "Closed hat", "Open hat", "Pedal hat", "Low tom", "Mid tom", "High tom", "Crash", "Ride" };
        return juce::isPositiveAndBelow (d, (int) drumKinds) ? names[d] : "";
    }

    /** How sure the drum finder must be of each part: with only drums to hear, and with music playing, whose own attacks
        can pass for a drum's. */
    struct DrumRules
    {
        std::array<float, drumKinds> sure   { 0.45f, 0.48f, 0.60f, 0.42f, 0.48f, 0.56f, 0.55f, 0.53f, 0.40f, 0.54f, 0.59f, 0.47f };
        std::array<float, drumKinds> inSong { 0.69f, 0.42f, 0.68f, 0.60f, 0.58f, 0.48f, 0.63f, 0.85f, 0.55f, 0.70f, 0.54f, 0.72f };
        float bass = 0.03f;             // how much surer a kick or a tom must be yet where a low note starts with it
        double apart = 0.035;           // seconds between two strokes of the same part, at least
    };

    /** How much music plays besides the drums, for each second of a clip: 0 (none) to 1. The note finder hears next to no
        notes in drums alone. */
    inline std::vector<float> musicIn (const Heard& h)
    {
        constexpr int each = 50;                                        // frames a second
        std::vector<float> keys ((size_t) ((h.frames + each - 1) / each), 0.0f), out (keys.size());
        for (int f = 0; f < h.frames; ++f)
            for (int k = 0; k < Heard::keys; ++k) if (h.byte (f, k, Heard::sounds) > 127) keys[(size_t) (f / each)] += 1.0f / each;
        for (int s = 0; s < (int) keys.size(); ++s)
        {
            float sum = 0; int n = 0;                                    // over five seconds
            for (int j = juce::jmax (0, s - 2); j <= juce::jmin ((int) keys.size() - 1, s + 2); ++j) { sum += keys[(size_t) j]; ++n; }
            out[(size_t) s] = juce::jlimit (0.0f, 1.0f, (sum / (float) n - 0.4f) / 0.8f);
        }
        return out;
    }

    /** The strokes of what the drum finder heard: `chance` and `hard` (0..1) for each part, 100 frames a second; and of
        what the note finder heard in the same clip, if it was asked. */
    inline void drumsOf (const std::vector<std::uint8_t>& heard, const Heard* notes, std::vector<Event>& out, DrumSettings ds = {}, DrumRules r = {})
    {
        out.clear();
        constexpr double frameSeconds = 0.01;
        constexpr int width = nets::Drums::answers;
        const int frames = (int) (heard.size() / (size_t) width);
        const auto at = [&] (int f, int c) { return f >= 0 && f < frames ? (float) heard[(size_t) f * (size_t) width + (size_t) c] / 255.0f : 0.0f; };
        const auto music = notes != nullptr ? musicIn (*notes) : std::vector<float>();
        const auto need = [&] (int f, int c)
        {
            const float m = music.empty() ? 0.0f : music[(size_t) juce::jlimit (0, (int) music.size() - 1, f / 100)];
            float s = r.sure[(size_t) c] + m * (r.inSong[(size_t) c] - r.sure[(size_t) c]);
            if (m > 0 && (c == kick || c == lowTom || c == midTom || c == highTom))
            {
                float low = 0;
                for (int j = f / 2 - 1; j <= f / 2 + 1; ++j) for (int k = 28; k <= (c == kick ? 45 : 57); ++k) low = juce::jmax (low, notes->at (j, k - Heard::lowest, Heard::starts));
                s += m * r.bass * low;
            }
            return s;
        };
        struct Stroke { double time; int part; float chance, hard, surer; bool kept = true; };
        std::vector<Stroke> strokes;
        for (int c = 0; c < drumKinds; ++c)
        {
            double last = -1.0e9;
            for (int f = 0; f < frames; ++f)
            {
                const float p = at (f, c), b = at (f - 1, c), a = at (f + 1, c);
                if (p < 0.1f || p < b || p <= a) continue;
                const float least = need (f, c);
                if (p < least) continue;
                const double t = juce::jmax (0.0, (f + peakBetween (b, p, a)) * frameSeconds);
                if (t - last < r.apart) continue;
                last = t;
                strokes.push_back ({ t, c, p, juce::jmax (at (f, c + drumKinds), 0.5f * (at (f - 1, c + drumKinds) + at (f + 1, c + drumKinds))), p / least });
            }
        }
        std::sort (strokes.begin(), strokes.end(), [] (const Stroke& p, const Stroke& q) { return p.time != q.time ? p.time < q.time : p.part < q.part; });
        // one hand, one hat: of the parts that are heard for one another, the surest at a moment is the one that was struck
        const auto family = [] (int c) { return c <= kick ? 0 : c <= clap ? 1 : c <= pedalHat ? 2 : c <= highTom ? 3 : 4; };
        for (size_t i = 0; i < strokes.size(); ++i)
            for (size_t j = i + 1; j < strokes.size() && strokes[j].time - strokes[i].time < 0.028; ++j)
            {
                auto &p = strokes[i], &q = strokes[j];
                if (p.part == q.part || ! p.kept || ! q.kept || family (p.part) != family (q.part)) continue;
                const float a = p.surer, b = q.surer;
                if (juce::jmin (p.chance, q.chance) > 0.75f && family (p.part) >= 3) continue;       // two toms, or a crash on the ride
                (a >= b ? q : p).kept = false;
            }
        for (size_t i = 0; i < strokes.size(); ++i)
        {
            const auto& s = strokes[i];
            if (! s.kept) continue;
            Event e;
            e.start = s.time;
            e.end = s.time + 0.1;
            if (s.part == openHat)          // it rings until the hat is closed
            {
                e.end = s.time + 0.6;
                for (size_t j = i + 1; j < strokes.size() && strokes[j].time < e.end; ++j)
                    if (strokes[j].kept && family (strokes[j].part) == 2) { e.end = juce::jmax (s.time + 0.03, strokes[j].time); break; }
            }
            e.pitch = ds.key[(size_t) s.part];
            e.velocity = juce::jlimit (8, 127, (int) std::lround (127.0f * s.hard));
            out.push_back (e);
        }
        std::sort (out.begin(), out.end(), [] (const Event& p, const Event& q) { return p.start != q.start ? p.start < q.start : p.pitch < q.pitch; });
        letGo (out);
    }

    inline bool hearDrums (const tn::MonoSource& x, double fs, std::vector<std::uint8_t>& kept, const Going& heard = {}, const nets::Drums& net = nets::Drums::shared())
    {
        kept.clear();
        float level = 0;
        if (! loudness (x, fs, level, asking (heard))) return false;
        if (level <= 0 || ! net.ok()) return true;
        return listen (x, fs, true, 0.6f / level, nets::Drums::bands * nets::Drums::views, nets::Drums::answers,
            [&] (const float* in, int n, float* out) { net.hear (in, n, out); },
            [&] (int, const float* a, const float*) { for (int i = 0; i < nets::Drums::answers; ++i) kept.push_back ((std::uint8_t) std::lround (juce::jlimit (0.0f, 1.0f, a[i]) * 255.0f)); }, heard);
    }

    /** A kit, alone or in a song. */
    inline bool drums (const tn::MonoSource& x, double fs, std::vector<Event>& out, const Going& going = {}, DrumSettings ds = {})
    {
        std::vector<std::uint8_t> kept;
        Heard notes;
        out.clear();
        if (! hearDrums (x, fs, kept, within (going, 0.0, 0.3)) || ! hearNotes (x, fs, notes, within (going, 0.3, 1.0))) return false;
        drumsOf (kept, &notes, out, ds);
        return true;
    }

    /** Converts audio of any length. False if stopped. */
    inline bool convert (Kind k, const tn::MonoSource& x, double fs, std::vector<Event>& out, const Going& going = {})
    {
        switch (k)
        {
            case Kind::melody:  return melody (x, fs, out, going);
            case Kind::harmony: return harmony (x, fs, out, going);
            case Kind::drums:   return drums (x, fs, out, going);
        }
        return true;
    }

    // the same for audio in memory
    inline std::vector<double> onsets (const float* x, juce::int64 n, double fs, double minGapSeconds = 0.03)
    {
        std::vector<double> out;
        onsets (tn::MonoSource::of (x, n), fs, minGapSeconds, out);
        return out;
    }
    inline std::vector<Event> melody (const float* x, juce::int64 n, double fs)                      { std::vector<Event> e; melody (tn::MonoSource::of (x, n), fs, e); return e; }
    inline std::vector<Event> harmony (const float* x, juce::int64 n, double fs, int maxVoices = 0)  { std::vector<Event> e; harmony (tn::MonoSource::of (x, n), fs, e, {}, maxVoices); return e; }
    inline std::vector<Event> drums (const float* x, juce::int64 n, double fs, DrumSettings ds = {}) { std::vector<Event> e; drums (tn::MonoSource::of (x, n), fs, e, {}, ds); return e; }

    inline std::vector<Event> convert (Kind k, const float* x, juce::int64 n, double fs)
    {
        std::vector<Event> out;
        convert (k, tn::MonoSource::of (x, n), fs, out);
        return out;
    }
}
