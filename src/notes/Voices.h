#pragma once

#include <set>
#include "notes/Poly.h"
#include <list>
#include <map>
#include <mutex>

/*  Every voice: the notes of a chord, a piano part or a mix, each edited as if it had been recorded by itself.

    They are found and told apart by Poly.h: which part of the spectrum is whose, frame by frame. From there on a voice is what a sung line
    is: its share is taken out of the recording as a sound of its own (in stereo, as loud on each side as it is there), its line of pitch is
    known, and everything the note tools can do is done to that sound (NotesCore.h: pitch, time, vibrato, slides, fades, copies, by the
    stretcher or by Tonkori's own voice engine). What is written is the recording, and for each edited voice what it is to be less what it
    was. What no voice claims (the hammer, the pick, a drum, the room) stays where it is; between edited voices the recording stays bit for
    bit.

    Each voice's difference is kept, so a new edit costs what that voice costs, whatever was edited before. */
namespace tonkori::notes
{
    constexpr int voicesVersion = 2;                   // of what is found, and of how it is taken apart (2: Convert to MIDI's new note finder)

    /** What was found: the voices with their harmonics, their lines one after another in one analysis, and the notes. */
    struct Voices
    {
        poly::Analysis found;
        Analysis lines;
        std::vector<Note> notes;
    };

    /** Lays the voices' lines out in one analysis, and makes the notes. */
    inline void layOut (Voices& v, juce::int64 length)
    {
        auto& a = v.lines;
        const double rate = v.found.fs;
        a = {};
        a.sampleRate = rate; a.numSamples = length; a.hop = hop * spread (rate); a.window = window * spread (rate); a.fine = true;
        v.notes.clear();
        for (size_t i = 0; i < v.found.notes.size(); ++i)
        {
            const auto& p = v.found.notes[i];
            const int many = (int) p.f0.size();
            const double t0 = v.found.frameTime (p.firstFrame), t1 = v.found.frameTime (p.lastFrame());
            const int from = juce::jmax (0, (int) std::ceil ((t0 * rate - a.window / 2) / a.hop)), to = juce::jmax (from, (int) std::floor ((t1 * rate - a.window / 2) / a.hop));
            Note n;
            n.voice = (int) i + 1; n.start = p.start; n.end = juce::jmax (p.start + 0.01, p.end);
            n.firstFrame = (int) a.frames.size();
            a.lines.push_back ({ n.firstFrame, from });
            std::vector<float> all;
            for (int f = from; f <= to; ++f)
            {
                const double at = juce::jlimit (0.0, (double) (many - 1), v.found.frameAt (((double) f * a.hop + a.window / 2) / rate) - p.firstFrame);
                const int k = juce::jmin (many - 1, (int) at), m = juce::jmin (many - 1, k + 1);
                const double u = at - k;
                double power = 0;
                for (int h = 0; h < poly::maxHarm; ++h) { const double x = ((1.0 - u) * p.amp[(size_t) k][(size_t) h] + u * p.amp[(size_t) m][(size_t) h]) * 4.0 / v.found.size.size; power += 0.5 * x * x; }
                PitchFrame q;
                q.midi = (float) hzToMidi (std::exp ((1.0 - u) * std::log (p.f0[(size_t) k]) + u * std::log (p.f0[(size_t) m])));
                q.confidence = 1;
                q.levelDb = q.fineDb = (float) (10.0 * std::log10 (power + 1.0e-12));
                a.frames.push_back (q);
                all.push_back (q.midi);
            }
            n.lastFrame = (int) a.frames.size() - 1;
            std::nth_element (all.begin(), all.begin() + (std::ptrdiff_t) all.size() / 2, all.end());
            n.centre = all[all.size() / 2];
            v.notes.push_back (n);
        }
        number (v.notes);
        inOrder (v.notes);
    }

    inline bool findVoices (const MonoSource& x, double rate, Voices& v, const KeepGoing& go = {}, int most = 0)
    {
        if (! poly::analyse (x, rate, v.found, go, most)) return false;
        // a note that rang out before the next one was played ends where it did: 45 dB under its loudest, for 50 ms (what comes after that is
        // the next one's beginning)
        for (auto& n : v.found.notes)
        {
            const auto power = [&n] (size_t i) { double p = 0; for (auto h : n.amp[i]) p += (double) h * h; return p; };
            double most_ = 0;
            for (size_t i = 0; i < n.amp.size(); ++i) most_ = juce::jmax (most_, power (i));
            size_t peak = 0;
            while (peak < n.amp.size() && power (peak) < most_) ++peak;
            size_t count = n.amp.size(), under = 0;
            for (size_t i = peak; i < n.amp.size(); ++i)
            {
                under = power (i) < 3.2e-5 * most_ ? under + 1 : 0;
                if (under >= 5 || (under > 0 && i + 1 == n.amp.size())) { count = i + 1 - under; break; }
            }
            if (count == n.amp.size() || count < 3) continue;
            n.f0 = std::vector<float> (n.f0.begin(), n.f0.begin() + count);
            n.amp = std::vector<std::array<float, poly::maxHarm>> (n.amp.begin(), n.amp.begin() + count);
            n.end = juce::jlimit (juce::jmin (n.end, n.start + 0.03), n.end, v.found.frameTime (n.lastFrame()));
        }
        layOut (v, x.length);
        return true;
    }

    //==============================================================================
    /** A stretch of audio, from a sample of the recording on. */
    struct Stretch
    {
        juce::int64 at = 0;
        juce::AudioBuffer<float> audio;
        juce::int64 end() const { return at + audio.getNumSamples(); }
    };

    /** Reads from anywhere: silence before the recording and after it. */
    inline bool readAround (const DiskAudio& x, juce::int64 start, int n, juce::AudioBuffer<float>& b)
    {
        const auto length = x.getNumSamples(), a = juce::jlimit ((juce::int64) 0, length, start), z = juce::jlimit ((juce::int64) 0, length, start + n);
        for (int c = 0; c < b.getNumChannels(); ++c) b.clear (c, 0, n);
        if (z <= a) return true;
        juce::AudioBuffer<float> part (b.getArrayOfWritePointers(), b.getNumChannels(), (int) (a - start), (int) (z - a));
        return x.read (a, (int) (z - a), part);
    }

    /** How loud each harmonic of the notes that sound in a frame really is. Two notes of a chord have harmonics in the same place (a fifth: every
        third of the one is every second of the other), and what is measured there is both of them, louder or softer as their waves happen to
        meet. So a harmonic that another note's lies on is taken from the harmonics of its own note beside it, which are free; and of a note
        that has none that are free (an octave over another) it is what the other leaves. */
    struct Harmonics
    {
        std::array<float, poly::maxHarm> level {};                   // in the mono mix
        std::array<bool, poly::maxHarm> met {};                      // another's lies on it
    };
    inline void tellApart (const std::vector<const poly::PolyNote*>& sounding, int f, double binHz, std::vector<Harmonics>& all)
    {
        using namespace poly;
        const auto count = sounding.size();
        all.assign (count, {});
        std::vector<char> none (count, 0);
        const auto hzOf = [f] (const PolyNote& n) { return (double) n.f0[(size_t) (f - n.firstFrame)]; };
        const auto nearest = [&] (size_t i, int h, const std::function<void (size_t, int, double)>& use)
        {
            const double hz = h * hzOf (*sounding[i]);
            for (size_t o = 0; o < count; ++o)
                if (o != i)
                    if (const double of = hzOf (*sounding[o]), k = std::round (hz / of); k >= 1.0) use (o, (int) k, std::abs (k * of - hz) / binHz);
        };
        for (size_t i = 0; i < count; ++i)
        {
            const auto& n = *sounding[i];
            const auto& amp = n.amp[(size_t) (f - n.firstFrame)];
            std::array<bool, maxHarm> free {};
            bool any = false;
            for (int h = 1; h <= maxHarm; ++h)
            {
                double near = 1.0e9, met = 1.0e9;                   // (the other's 25th harmonic is not known, but it is there)
                nearest (i, h, [&] (size_t, int k, double d) { near = juce::jmin (near, d); if (k <= maxHarm) met = juce::jmin (met, d); });
                free[(size_t) h - 1] = near >= 3.0 && amp[(size_t) h - 1] > 0.0f;
                all[i].met[(size_t) h - 1] = met < 1.5;
                any = any || free[(size_t) h - 1];
            }
            none[i] = ! any;
            for (int h = 1; h <= maxHarm; ++h)
            {
                auto& to = all[i].level[(size_t) h - 1];
                to = amp[(size_t) h - 1];
                if (free[(size_t) h - 1] || ! any || to <= 0.0f) continue;
                int below = h - 1, above = h + 1;
                while (below >= 1 && ! free[(size_t) below - 1]) --below;
                while (above <= maxHarm && ! free[(size_t) above - 1]) ++above;
                const auto db = [&amp] (int k) { return 20.0 * std::log10 (amp[(size_t) k - 1] + 1.0e-9); };
                double v;
                if (below >= 1 && above <= maxHarm) v = db (below) + (db (above) - db (below)) * std::log ((double) h / below) / std::log ((double) above / below);
                else if (below >= 1) v = db (below) - 20.0 * std::log10 ((double) h / below);
                else v = db (above);
                to = (float) std::pow (10.0, v / 20.0);
            }
        }
        for (size_t i = 0; i < count; ++i)
        {
            if (! none[i]) continue;
            const auto& n = *sounding[i];
            for (int h = 1; h <= maxHarm; ++h)
            {
                const double m = n.amp[(size_t) (f - n.firstFrame)][(size_t) h - 1];
                double others = 0;
                int alike = 1;
                nearest (i, h, [&] (size_t o, int k, double d) { if (d >= 1.5 || k > maxHarm) return; if (none[o]) ++alike; else others += juce::square ((double) all[o].level[(size_t) k - 1]); });
                all[i].level[(size_t) h - 1] = (float) std::sqrt (juce::jmax (0.05 * m * m, m * m - others) / alike);
            }
        }
    }

    /** One voice taken out of the recording. `out`: what the recording changes by when it is gone. `alone`: its sound; where another voice's harmonic
        lies on one of its own that is played anew, as loud as it is (`whole`), or is its share of what is there (then the two add up to the recording). */
    inline bool takeOut (const std::function<bool (juce::int64 start, int n, juce::AudioBuffer<float>& to)>& read, int channels, juce::int64 length, const Voices& v, int voice, bool whole, Stretch* out, Stretch* alone, const KeepGoing& go = {}, const std::set<int>& unheard = {})
    {
        using namespace poly;
        if (voice < 0 || voice >= (int) v.found.notes.size()) return false;
        const auto& me = v.found.notes[(size_t) voice];
        const auto& z = v.found.size;
        const int size = z.size, bins = z.bins, first = me.firstFrame, last = me.lastFrame();
        const double rate = v.found.fs, binHz = rate / size;
        std::vector<const PolyNote*> beside;                         // those that sound with it
        for (auto& n : v.found.notes) if (&n != &me && unheard.count ((int) (&n - v.found.notes.data())) == 0 && ! n.f0.empty() && n.firstFrame <= last && n.lastFrame() >= first) beside.push_back (&n);
        const auto from = z.start (first), to = z.start (last) + size;
        juce::AudioBuffer<float> dry (channels, (int) (to - from)), gone (channels, dry.getNumSamples()), own (channels, dry.getNumSamples());
        if (! read (from, dry.getNumSamples(), dry)) return false;
        gone.clear(); own.clear();
        juce::dsp::FFT fft (z.order);
        std::vector<std::vector<float>> spectrum ((size_t) channels, std::vector<float> ((size_t) size * 2));
        std::vector<float> mono ((size_t) (2 * bins)), less ((size_t) size * 2), mine ((size_t) size * 2);
        std::vector<const PolyNote*> sounding;
        std::vector<Seat> seats;
        std::vector<Harmonics> levels;
        std::vector<float> again ((size_t) ((last - first + 1) * maxHarm * channels), 0.0f);         // how loud each harmonic that is played anew is
        for (int f = first; f <= last; ++f)
        {
            if (go && (f & 15) == 0 && ! go()) return false;
            sounding.assign (1, &me);
            for (auto* n : beside) if (n->firstFrame <= f && n->lastFrame() >= f) sounding.push_back (n);
            std::fill (mono.begin(), mono.end(), 0.0f);
            const int at = (int) (z.start (f) - from);
            for (int c = 0; c < channels; ++c)
            {
                auto& s = spectrum[(size_t) c];
                std::copy (dry.getReadPointer (c, at), dry.getReadPointer (c, at) + size, s.begin());
                forward (fft, z, s.data());
                for (size_t k = 0; k < mono.size(); ++k) mono[k] += s[k] / (float) channels;
            }
            if (channels > 1) seat (sounding, f, binHz, bins, spectrum, mono.data(), seats); else seats.assign (sounding.size(), {});
            tellApart (sounding, f, binHz, levels);
            const double f0 = me.f0[(size_t) (f - first)];
            for (int c = 0; c < channels; ++c)
            {
                const float* X = spectrum[(size_t) c].data();
                std::fill (less.begin(), less.end(), 0.0f);
                std::fill (mine.begin(), mine.end(), 0.0f);
                // what a note is expected to have at a bin, by the harmonics as they were told apart
                const auto expect = [&] (size_t s, int k, double* here)
                {
                    const auto& n = *sounding[s];
                    const double hz = n.f0[(size_t) (f - n.firstFrame)], h0 = k * binHz / hz;
                    double sum = 0;
                    for (int h = juce::jmax (1, (int) std::floor (h0 - 1.0)); h <= juce::jmin (maxHarm, (int) std::ceil (h0 + 1.0)); ++h)
                    {
                        const double level = levels[s].level[(size_t) h - 1] * seats[s * (size_t) channels + (size_t) c].harmonic[(size_t) h - 1];
                        sum += level * lobe (k - h * hz / binHz);
                        if (here != nullptr && std::abs (k - h * hz / binHz) < 2.0) *here = level;
                    }
                    return sum;
                };
                // the harmonics that are met: how much of what is there stays, so that the others are as loud as they are
                std::array<float, maxHarm> stays {};
                for (int h = 1; h <= maxHarm; ++h)
                {
                    const double pos = h * f0 / binHz;
                    if (pos >= bins - 3) break;
                    if (! levels[0].met[(size_t) h - 1]) continue;
                    double others = 0;
                    for (size_t s = 1; s < sounding.size(); ++s)
                    {
                        const double hz = sounding[s]->f0[(size_t) (f - sounding[s]->firstFrame)], k = std::round (pos * binHz / hz);
                        if (k >= 1 && k <= maxHarm && std::abs (k * hz / binHz - pos) < 1.5) others += juce::square ((double) levels[s].level[(size_t) k - 1] * seats[s * (size_t) channels + (size_t) c].harmonic[(size_t) k - 1]);
                    }
                    const float there = peakNear (X, bins, pos);
                    stays[(size_t) h - 1] = there > 1.0e-7f ? (float) juce::jlimit (0.0, 2.0, std::sqrt (others) / there) : 0.0f;
                    again[(size_t) (((f - first) * maxHarm + h - 1) * channels + c)] = levels[0].level[(size_t) h - 1] * seats[(size_t) c].harmonic[(size_t) h - 1] * 4.0f / (float) size;
                }
                for (int k = 1; k < bins - 1; ++k)
                {
                    const double e = expect (0, k, nullptr);
                    if (e <= 0) continue;
                    double all = e;
                    for (size_t s = 1; s < sounding.size(); ++s) all += expect (s, k, nullptr);
                    const double share = juce::jlimit (0.0, 1.0, e / juce::jmax ((double) magAt (X, k), all));
                    const int h = juce::jlimit (1, maxHarm, (int) std::lround (k * binHz / f0));
                    const bool met = whole && levels[0].met[(size_t) h - 1] && std::abs (k - h * f0 / binHz) < 2.0;
                    const auto l = (float) (met ? stays[(size_t) h - 1] - 1.0f : -share), m = (float) (met ? 0.0 : share);
                    for (int q = 0; q < 2; ++q)
                    {
                        const float sign = q == 0 ? 1.0f : -1.0f;
                        less[(size_t) (2 * k + q)] = X[2 * k + q] * l; less[(size_t) (2 * (size - k) + q)] = sign * less[(size_t) (2 * k + q)];
                        mine[(size_t) (2 * k + q)] = X[2 * k + q] * m; mine[(size_t) (2 * (size - k) + q)] = sign * mine[(size_t) (2 * k + q)];
                    }
                }
                if (out != nullptr) inverseAdd (fft, z, less.data(), gone.getWritePointer (c, at));
                if (alone != nullptr) inverseAdd (fft, z, mine.data(), own.getWritePointer (c, at));
            }
        }
        if (alone != nullptr && whole)
        {
            // the harmonics that are met, from the line of its pitch: all in step with its first
            const int frames = last - first + 1;
            double turn = 0;
            for (int i = 0; i < own.getNumSamples(); ++i)
            {
                const double pos = juce::jlimit (0.0, (double) (frames - 1), ((double) i - size * 0.5) / z.hop);
                const int p = (int) pos, q = juce::jmin (frames - 1, p + 1);
                const double u = pos - p, hz = (1.0 - u) * me.f0[(size_t) p] + u * me.f0[(size_t) q];
                turn += hz / rate; turn -= std::floor (turn);
                // (in and out as the window does at the ends)
                const double edge = juce::jlimit (0.0, 1.0, juce::jmin ((double) i / (0.5 * size), (double) (own.getNumSamples() - 1 - i) / (0.5 * size))), in = edge * edge * (3.0 - 2.0 * edge);
                for (int h = 1; h <= maxHarm; ++h)
                {
                    const float *a = again.data() + (size_t) ((p * maxHarm + h - 1) * channels), *b = again.data() + (size_t) ((q * maxHarm + h - 1) * channels);
                    double sine = 2.0;
                    for (int c = 0; c < channels; ++c)
                    {
                        const double level = (1.0 - u) * a[c] + u * b[c];
                        if (level <= 0.0) continue;
                        if (sine > 1.5) sine = std::sin (juce::MathConstants<double>::twoPi * h * turn);
                        own.addSample (c, i, (float) (in * level * sine));
                    }
                }
            }
        }
        const auto a = juce::jmax ((juce::int64) 0, from), e = juce::jmin (length, to);
        for (auto [s, b] : { std::pair<Stretch*, juce::AudioBuffer<float>*> { out, &gone }, { alone, &own } })
        {
            if (s == nullptr) continue;
            s->at = a;
            s->audio.setSize (channels, (int) juce::jmax ((juce::int64) 0, e - a));
            for (int c = 0; c < channels; ++c) if (e > a) s->audio.copyFrom (c, 0, *b, c, (int) (a - from), (int) (e - a));
        }
        return e > a;
    }

    /** One voice alone. */
    inline bool aloneOf (const std::function<bool (juce::int64 start, int n, juce::AudioBuffer<float>& to)>& read, int channels, juce::int64 length, const Voices& v, int voice, Stretch& s, const KeepGoing& go = {})
    {
        return takeOut (read, channels, length, v, voice, true, nullptr, &s, go);
    }

    /** What a voice's edits change: what it is to be, less what it was. `parts`: its notes, in order, and copies of them. False when stopped, or
        when `why` says so. `unheard`: voices (from 0) that were found and are not notes: what lies at their harmonics is the others'. */
    inline bool changeOf (const std::function<bool (juce::int64 start, int n, juce::AudioBuffer<float>& to)>& read, int channels, juce::int64 length, const Voices& v, int voice, std::vector<Note> parts, Engine engine,
                          Stretch& change, const KeepGoing& go = {}, juce::String* why = nullptr, const std::set<int>& unheard = {})
    {
        const double rate = v.found.fs;
        const bool one = parts.size() == 1 && ! parts[0].copy && ! parts[0].pitchEdited() && ! parts[0].timeEdited() && parts[0].inside.empty() && parts[0].fadeIn <= 0 && parts[0].fadeOut <= 0;
        if (one || (! parts.empty() && std::all_of (parts.begin(), parts.end(), [] (const Note& n) { return n.mute; })))
        {
            // louder, softer or gone: all of its share
            const double g = parts[0].mute ? 0.0 : std::pow (10.0, parts[0].gainDb / 20.0);
            if (! takeOut (read, channels, length, v, voice, g < 1.0, g < 1.0 ? &change : nullptr, g < 1.0 ? nullptr : &change, go, unheard)) return false;
            change.audio.applyGain ((float) std::abs (1.0 - g));
            return true;
        }
        Stretch out, alone;
        if (! takeOut (read, channels, length, v, voice, true, &out, &alone, go, unheard)) return false;

        // what sounds of it before and after the note (the window it was measured with, the end of its ring) belongs to its first and its last part
        const double first = (double) alone.at / rate, last = (double) alone.end() / rate;
        double lowest = first, highest = last;
        for (auto& n : parts)
        {
            const double s = n.start, e = n.end, ns = n.editedStart(), ne = n.editedEnd();
            const bool isFirst = std::none_of (parts.begin(), parts.end(), [&] (const Note& o) { return ! o.copy && o.start < s - 1.0e-9; }), isLast = std::none_of (parts.begin(), parts.end(), [&] (const Note& o) { return ! o.copy && o.end > e + 1.0e-9; });
            const double ds = isFirst ? juce::jmin (juce::jmax (0.0, s - first), ns) : 0.0, de = isLast ? juce::jmax (0.0, last - e) : 0.0;
            n.start = s - ds; n.end = e + de;
            const bool timed = n.newStart >= 0 || n.newEnd >= 0;
            if (timed) { n.newStart = ns - ds; n.newEnd = ne + de; }
            const double L = juce::jmax (1.0e-6, n.end - n.start), N = juce::jmax (1.0e-6, n.editedEnd() - n.editedStart());
            for (auto& [x, y] : n.inside) { x = (s + x * (e - s) - n.start) / L; y = (ns + y * (ne - ns) - n.editedStart()) / N; }
            for (auto& q : n.drawn) q.first = (s + q.first * (e - s) - n.start) / L;
            if (n.fadeIn > 0) n.fadeIn += ds;
            if (n.fadeOut > 0) n.fadeOut += de;
            lowest = juce::jmin (lowest, n.editedStart()); highest = juce::jmax (highest, n.editedEnd());
        }

        // a recording of its own, with silence around it
        const auto& tape = v.lines;
        const int step = tape.hop;
        const auto from = juce::jmax ((juce::int64) 0, (juce::int64) ((lowest - 0.3) * rate) / step * step), to = juce::jmin (length, (juce::int64) std::ceil ((highest + 0.3) * rate));
        if (to - from < 2 * tape.window) { change = std::move (out); return true; }
        juce::AudioBuffer<float> own (channels, (int) (to - from));
        own.clear();
        for (int c = 0; c < channels; ++c)
            if (const auto p = juce::jmax (from, alone.at), q = juce::jmin (to, alone.end()); q > p) own.copyFrom (c, (int) (p - from), alone.audio, c, (int) (p - alone.at), (int) (q - p));
        const auto disk = onDisk (own, rate, why);
        if (disk == nullptr) return false;
        Analysis a;
        a.sampleRate = rate; a.numSamples = to - from; a.hop = step; a.window = tape.window; a.fine = true;
        a.frames.resize ((size_t) juce::jmax ((juce::int64) 0, (a.numSamples - a.window) / a.hop + 1));
        const auto& line = tape.lines[(size_t) voice];
        const int behind = (int) (from / step), many = (voice + 1 < (int) tape.lines.size() ? tape.lines[(size_t) voice + 1].first : (int) tape.frames.size()) - line.first;
        for (int k = 0; k < many; ++k) if (const int f = line.at + k - behind; f >= 0 && f < (int) a.frames.size()) a.frames[(size_t) f] = tape.frames[(size_t) (line.first + k)];
        const double t0 = (double) from / rate;
        for (auto& n : parts)
        {
            n.start -= t0; n.end -= t0;
            if (n.newStart >= 0) n.newStart = juce::jmax (0.0, n.newStart - t0);
            if (n.newEnd >= 0) n.newEnd = juce::jmax (0.0, n.newEnd - t0);
            const auto put = [&] (int f) { return juce::jlimit (0, juce::jmax (0, (int) a.frames.size() - 1), f - line.first + line.at - behind); };
            n.firstFrame = put (n.firstFrame); n.lastFrame = put (n.lastFrame); n.voice = 0;
        }
        std::stable_sort (parts.begin(), parts.end(), [] (const Note& x, const Note& y) { return x.copy != y.copy ? y.copy : x.start < y.start; });
        const auto e = render (disk, a, parts, go, why, nullptr, engine);
        if (e == nullptr) return false;
        // without what it was, and with what it is now
        auto p = out.at, q = out.end();
        for (auto& r : e->where()) { p = juce::jmin (p, from + r.getStart()); q = juce::jmax (q, from + r.getEnd()); }
        p = juce::jmin (p, alone.at); q = juce::jmin (length, juce::jmax (q, alone.end()));
        change.at = p;
        change.audio.setSize (channels, (int) (q - p));
        change.audio.clear();
        if (const auto s = juce::jmax ((juce::int64) 0, p - from), z = juce::jmin ((juce::int64) own.getNumSamples(), q - from); z > s && ! e->read (s, (int) (z - s), change.audio, (int) (from + s - p))) return false;
        for (int c = 0; c < channels; ++c) change.audio.addFrom (c, (int) (out.at - p), out.audio, c, 0, out.audio.getNumSamples());
        return true;
    }

    //==============================================================================
    /** The voices whose sound is to be another, each with its parts. */
    inline std::map<int, std::vector<Note>> editedVoices (const std::vector<Note>& notes)
    {
        std::map<int, std::vector<Note>> all;
        for (auto& n : notes) if (n.voice > 0) all[n.voice - 1].push_back (n);
        for (auto it = all.begin(); it != all.end();) if (std::none_of (it->second.begin(), it->second.end(), [] (const Note& n) { return n.edited() || n.copy; })) it = all.erase (it); else ++it;
        return all;
    }

    /** Notes that were written down from another finding, for the voices that are found now: each edit goes to the note at its pitch and its time.
        A note's parts and copies stay together, and keep their ids. What was found and is in none of them is added as it is; `lost` counts the
        edited voices that no note answers to. */
    inline std::vector<Note> carried (const std::vector<Note>& notes, const Voices& v, int* lost = nullptr)
    {
        struct Old { double start = 1.0e9, end = 0, pitch = 0; bool edited = false; std::vector<const Note*> parts; };
        std::map<int, Old> old;
        for (auto& n : notes)
        {
            auto& o = old[n.voice];
            o.start = juce::jmin (o.start, n.start); o.end = juce::jmax (o.end, n.end); o.edited = o.edited || n.edited() || n.copy;
            o.pitch += n.centre - n.seat;
            o.parts.push_back (&n);
        }
        struct Pair { double shared; bool edited; const Old* o; size_t to; };
        std::vector<Pair> pairs;
        for (auto& [number_, o] : old)
            for (size_t i = 0; i < v.notes.size(); ++i)
            {
                const auto& f = v.notes[i];
                const double both = juce::jmin (o.end, f.end) - juce::jmax (o.start, f.start), shorter = juce::jmin (o.end - o.start, f.end - f.start);
                if (std::abs (o.pitch / (double) o.parts.size() - f.centre) < 0.6 && both > 0.5 * shorter) pairs.push_back ({ both, o.edited, &o, i });
            }
        std::stable_sort (pairs.begin(), pairs.end(), [] (const Pair& a, const Pair& b) { return a.edited != b.edited ? a.edited : a.shared > b.shared; });
        std::map<const Old*, size_t> to;
        std::vector<char> taken (v.notes.size(), 0);
        for (auto& p : pairs) if (! taken[p.to] && to.find (p.o) == to.end()) { taken[p.to] = 1; to[p.o] = p.to; }

        std::vector<Note> all;
        int gone = 0;
        for (auto& [number_, o] : old)
        {
            const auto it = to.find (&o);
            if (it == to.end()) { gone += o.edited ? 1 : 0; continue; }
            const auto& f = v.notes[it->second];
            for (auto* p : o.parts)
            {
                auto n = *p;
                n.voice = f.voice;
                // its outer ends are the found note's; where it was split stays
                n.start = p->start <= o.start + 1.0e-6 ? f.start : juce::jmax (f.start, p->start);
                n.end = p->end >= o.end - 1.0e-6 ? f.end : juce::jmin (f.end, p->end);
                if (n.end - n.start < 0.01) continue;
                if (o.parts.size() == 1) n.centre = f.centre + p->seat;
                n.firstFrame = f.firstFrame; n.lastFrame = f.lastFrame;
                if (n.start > f.start) n.firstFrame = juce::jlimit (f.firstFrame, f.lastFrame, frameIn (v.lines, f, n.start));
                if (n.end < f.end) n.lastFrame = juce::jlimit (n.firstFrame, f.lastFrame, frameIn (v.lines, f, n.end) - 1);
                all.push_back (n);
            }
        }
        for (size_t i = 0; i < taken.size(); ++i) if (! taken[i]) { all.push_back (v.notes[i]); all.back().id = 0; }
        number (all);
        inOrder (all);
        if (lost != nullptr) *lost = gone;
        return all;
    }

    /** The differences that were made, the last used the longest: up to 400 MB of them. Any thread. */
    class Changes
    {
    public:
        std::shared_ptr<const Stretch> get (juce::uint64 mark)
        {
            const std::lock_guard<std::mutex> l (lock);
            for (auto it = all.begin(); it != all.end(); ++it) if (it->first == mark) { all.splice (all.begin(), all, it); return all.front().second; }
            return {};
        }
        void put (juce::uint64 mark, std::shared_ptr<const Stretch> s)
        {
            const std::lock_guard<std::mutex> l (lock);
            bytes += sizeOf (*s);
            all.push_front ({ mark, std::move (s) });
            while (bytes > (size_t) 400 << 20 && all.size() > 1) { bytes -= sizeOf (*all.back().second); all.pop_back(); }
        }

    private:
        static size_t sizeOf (const Stretch& s) { return (size_t) s.audio.getNumChannels() * (size_t) s.audio.getNumSamples() * sizeof (float); }
        std::mutex lock;
        std::list<std::pair<juce::uint64, std::shared_ptr<const Stretch>>> all;
        size_t bytes = 0;
    };
}
