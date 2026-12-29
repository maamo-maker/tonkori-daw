#pragma once

#include "stems/Separator.h"
#include "stems/StemPlan.h"
#include "stems/StemFiles.h"
#include "stems/Purify.h"
#include "util/FloatWav.h"
#include "midi/ClipStream.h"
#include "model/Groups.h"
#include "model/Consolidate.h"

/*  Separate Stems (Live 12.3, RipX, Logic's Stem Splitter): an audio clip becomes its instruments, each on a new
    track right under the clip's track, inside a group with the clip's name, where the clip played. The clip
    itself is muted (one Undo brings everything back).

    - Fast: drums, bass, vocals, other. Best: drums, bass, vocals, guitar, piano, other (see Separator.h).
    - Purity (Purify.h) cleans what one stem took from another; what the gates take goes to a Residual track,
      so the stems and the Residual add up to the clip exactly.
    - Optionally each stem is also turned into MIDI, the way its instrument plays: drums as drums, bass and
      voice as a melody, guitar, piano and the rest as harmony; each on a MIDI track under its stem.

    A clip of any length takes the same memory (28 Dec 2026: a long one took 129 GB): its audio is read from its file as it
    is needed, the separator's stems wait in working files, and the finished ones are written as they are cleaned. The
    working files are in a hidden folder beside the session's audio (StemFiles.h), and go when the job is done, is
    cancelled or fails. */

namespace tonkori::stems
{
    /** The clip's audible audio in memory, stereo (a mono file as both sides), at the file's rate: for short clips. */
    struct ClipStereo
    {
        juce::AudioBuffer<float> audio;
        a2m::ClipAudio forMidi;     // its timing (start, speed)
    };

    inline bool readClipStereo (te::AudioClipBase& clip, ClipStereo& out)
    {
        a2m::ClipStream s;
        if (! a2m::ClipStream::of (clip, s) || s.length > std::numeric_limits<int>::max() / 2) return false;
        const int n = (int) s.length;
        out.audio.setSize (2, n);
        const auto read = s.stereo();
        if (! read || ! read (0, n, out.audio.getWritePointer (0), out.audio.getWritePointer (1))) return false;
        out.forMidi = s.timing();
        return true;
    }

    /** Samples that are not numbers (NaN, infinity): one in a stem would silence or wreck the mix it plays into, and its
        MIDI would be noise. */
    inline int nonFinite (const float* d, int n)
    {
        int bad = 0;
        for (int k = 0; k < n; ++k) bad += std::isfinite (d[k]) ? 0 : 1;
        return bad;
    }
    inline int nonFinite (const juce::AudioBuffer<float>& b)
    {
        int n = 0;
        for (int ch = 0; ch < b.getNumChannels(); ++ch) n += nonFinite (b.getReadPointer (ch), b.getNumSamples());
        return n;
    }

    /** How a stem's instrument plays, for MIDI: drums, a melody (one voice), or harmony. */
    inline a2m::Kind midiKindFor (const juce::String& stem)
    {
        const auto s = stem.toLowerCase();
        if (s.contains ("drum")) return a2m::Kind::drums;
        if (s.contains ("bass") || s.contains ("vocal")) return a2m::Kind::melody;
        return a2m::Kind::harmony;
    }

    /** What the work makes: the stems (and Residual) as finished files at the clip's rate, and each stem's MIDI if asked.
        The files are in the job's working folder, which goes with this unless `place` has moved them out of it. */
    struct Separated
    {
        juce::StringArray names;
        std::vector<juce::File> files;
        std::vector<std::vector<a2m::Event>> midi;
        double sampleRate = 48000.0;
        juce::int64 length = 0;
        juce::String error;
        bool cancelled = false;
        double modelSeconds = 0;                    // how long the models took, with how many workers, for how much audio
        double modelAudio = 0;
        int workers = 1;
        std::shared_ptr<WorkFolder> work;
    };

    /** A finished stem's file: 32-bit float, as it is written. (Past 4 GB it is an RF64 WAV, which every reader here knows.) */
    class StemWriter
    {
    public:
        StemWriter (const juce::File& f, double rate)
        {
            juce::WavAudioFormat wav;
            auto os = f.createOutputStream (1 << 18);
            if (os == nullptr || ! os->openedOk()) return;
            writer.reset (wav.createWriterFor (os.get(), rate, 2, 32, {}, 0));
            if (writer != nullptr) os.release();
        }
        bool ok() const { return writer != nullptr; }
        bool write (const float* l, const float* r, int n)
        {
            const float* both[2] = { l, r };
            for (int ch = 0; ch < 2; ++ch) for (int i = 0; i < n; ++i) energy += (double) both[ch][i] * both[ch][i];
            return writer != nullptr && writer->writeFromFloatArrays (both, 2, n);
        }
        bool close() { const bool good = writer != nullptr && writer->flush(); writer = nullptr; return good; }
        double energy = 0;
    private:
        std::unique_ptr<juce::AudioFormatWriter> writer;
    };

    /** Joins the sections of a clip into the finished stems: where two meet they crossfade, the two weights always adding up
        to one, so that the stems and the Residual still add up to the clip. With one section it only passes the audio on. */
    class SectionJoin
    {
    public:
        using Out = std::function<bool (const float* const* channels, int n)>;
        SectionJoin (int channelCount, int jointSamples, Out o) : channels (channelCount), joint (jointSamples), tail (channelCount, juce::jmax (1, jointSamples)), out (std::move (o)) {}

        /** The next section: it is heard from `start` and gives [from, to) of the clip, ramped over the joint around each end
            that meets another. */
        void begin (juce::int64 start, juce::int64 from, juce::int64 to, bool first, bool last)
        {
            at = start; a = first ? from : from - joint / 2; b = last ? to : to - joint / 2;
            up = ! first; down = ! last;
        }

        bool put (const float* const* x, int n)
        {
            for (int i = 0; i < n;)
            {
                const auto t = at + i;
                const auto until = t < a ? a : up && t < a + joint ? a + joint : t < b ? b : down && t < b + joint ? b + joint : at + n;
                const int now = (int) (juce::jmin (until, at + n) - t);
                if (t >= a && t < (down ? b + joint : b))
                {
                    if (up && t < a + joint)
                    {
                        // the start of this section over the end of the last
                        if (mixed.getNumSamples() < now) mixed.setSize (channels, now);
                        for (int c = 0; c < channels; ++c)
                            for (int k = 0; k < now; ++k)
                            {
                                const int j = (int) (t - a) + k;
                                const float w = ((float) j + 0.5f) / (float) joint;
                                mixed.setSample (c, k, tail.getSample (c, j) + w * x[c][i + k]);
                            }
                        if (! out (mixed.getArrayOfReadPointers(), now)) return false;
                    }
                    else if (t < b)
                    {
                        from.resize ((size_t) channels);
                        for (int c = 0; c < channels; ++c) from[(size_t) c] = x[c] + i;
                        if (! out (from.data(), now)) return false;
                    }
                    else
                        for (int c = 0; c < channels; ++c)
                            for (int k = 0; k < now; ++k)
                            {
                                const int j = (int) (t - b) + k;
                                tail.setSample (c, j, (1.0f - ((float) j + 0.5f) / (float) joint) * x[c][i + k]);
                            }
                }
                i += now;
            }
            at += n;
            return true;
        }

    private:
        int channels, joint;
        juce::int64 at = 0, a = 0, b = 0;
        bool up = false, down = false;
        juce::AudioBuffer<float> tail, mixed;
        std::vector<const float*> from;
        Out out;
    };

    /** The work itself (a background thread): separate, purify, and convert to MIDI. `beside` is the folder the stems will go
        to; the working folder is made in it. `progress` returns false to cancel, and is asked several times a second. */
    inline Separated separateClip (const a2m::ClipStream& clip, const SeparateOptions& o, const juce::File& models, const juce::File& beside,
                                   std::function<bool (double, const juce::String&)> progress, const ModelMaker& model = {})
    {
        Separated out;
        out.sampleRate = clip.sampleRate;
        out.length = clip.length;
        const auto n = clip.length;
        const double rate = clip.sampleRate;
        const auto step = [&] (double p, const juce::String& what) { return ! progress || progress (p, what); };
        const auto fail = [&] (const juce::String& why) { out.error = why; out.files.clear(); out.names.clear(); out.midi.clear(); out.work = nullptr; return out; };
        const auto cancel = [&] { fail ({}); out.cancelled = true; return out; };
        const auto diskFull = [&] { return "The stems could not be written: the disk is full, or is no longer there (" + memory::amount (beside.getBytesFreeOnVolume()) + " free). Nothing was placed."; };

        // the plan fits the number of chunks to the Mac by what one takes; while they run, what the app really holds has the
        // last word: a chunk is begun beside others only while there is room for it under the guard's limit
        const auto allMemory = memory::total()();
        const auto limit = allMemory > 0 ? memory::limitFor (allMemory, (juce::int64) perf::memoryBytes()) : 0;
        const auto room = [limit] { return limit <= 0 || (juce::int64) perf::memoryBytes() + bytesPerWorker / 10 * 8 < limit / 100 * 95; };

        try
        {
            // the whole clip once: samples that are not numbers make stems that are not numbers either, so nothing is separated
            // or placed, and the reason is said (Build 70: on the build Mac the robot's stems came out as NaN, and their MIDI as
            // 315 false hits)
            constexpr int count = 65536;
            std::vector<float> l ((size_t) count), r ((size_t) count);
            const double scanShare = 0.01;
            auto mix = clip.stereo();
            if (! mix) return fail ("The clip's audio could not be read");
            double mixEnergy = 0;
            juce::int64 bad = 0;
            for (juce::int64 at = 0; at < n; at += count)
            {
                if (! step (scanShare * (double) at / (double) n, "Reading the clip")) return cancel();
                const int now = (int) juce::jmin ((juce::int64) count, n - at);
                if (! mix (at, now, l.data(), r.data())) return fail ("The clip's audio could not be read");
                bad += nonFinite (l.data(), now) + nonFinite (r.data(), now);
                for (int i = 0; i < now; ++i) mixEnergy += (double) l[(size_t) i] * l[(size_t) i] + (double) r[(size_t) i] * r[(size_t) i];
            }
            if (n <= 0) return fail ("No audio");
            if (bad > 0) return fail ("The clip has " + juce::String (bad) + " samples that are not numbers: nothing was separated.");

            out.work = WorkFolder::make (beside);
            if (out.work == nullptr) return fail ("A working folder could not be made in " + beside.getFullPathName());

            // the finished files, and what is written to them: the stems as they are cleaned, and the clip less all of them
            const auto stems = stemNames (o.quality);
            const int S = stems.size();
            std::vector<std::unique_ptr<StemWriter>> writers;
            for (int j = 0; j < S + (o.residual ? 1 : 0); ++j)
            {
                out.names.add (j < S ? stems[j] : juce::String ("Residual"));
                out.files.push_back (out.work->file (juce::String (j + 1) + " " + out.names[j] + ".wav"));
                writers.push_back (std::make_unique<StemWriter> (out.files.back(), rate));
                if (! writers.back()->ok()) return fail (diskFull());
            }
            auto mixForResidual = clip.stereo();
            juce::int64 written = 0;
            juce::String problem;                   // why a write was refused, when it was not the disk
            const auto notNumbers = [&] (int stem, juce::int64 at)
            {
                return "The " + stems[stem] + " stem came out with samples that are not numbers, " + plan::time ((double) at / rate) + " into the clip: nothing was placed.";
            };
            const auto write = [&] (const float* const* x, int m)
            {
                for (int j = 0; j < 2 * S; ++j)
                    if (nonFinite (x[j], m) > 0) { problem = notNumbers (j / 2, written); return false; }
                for (int i = 0; i < m;)
                {
                    const int now = juce::jmin ((int) count, m - i);
                    if (o.residual)
                    {
                        if (! mixForResidual (written, now, l.data(), r.data())) { problem = "The clip's audio could not be read"; return false; }
                        for (int j = 0; j < S; ++j)
                        {
                            juce::FloatVectorOperations::subtract (l.data(), x[2 * j] + i, now);
                            juce::FloatVectorOperations::subtract (r.data(), x[2 * j + 1] + i, now);
                        }
                        if (! writers.back()->write (l.data(), r.data(), now)) return false;
                    }
                    for (int j = 0; j < S; ++j)
                        if (! writers[(size_t) j]->write (x[2 * j] + i, x[2 * j + 1] + i, now)) return false;
                    written += now;
                    i += now;
                }
                return true;
            };

            // the clip whole, or in sections: each hears a little of its neighbours, and crossfades with them
            const double midiShare = o.toMidi ? 0.15 : 0.0, purifyShare = o.purity > 0 ? 0.12 : 0.02;
            const double sepShare = 1.0 - midiShare - purifyShare - scanShare;
            const int parts = plan::sectionsIn (clip.seconds(), o.section);
            const auto context = (juce::int64) (plan::context * rate);
            const int joint = parts > 1 ? (int) (plan::joint * rate) / 2 * 2 : 0;
            SectionJoin join (2 * S, joint, write);
            auto mixForModels = clip.stereo(), mixForCleaning = clip.stereo();
            if (! mixForResidual || ! mixForModels || ! mixForCleaning) return fail ("The clip's audio could not be read");
            for (int k = 0; k < parts; ++k)
            {
                const auto from = n * k / parts, to = n * (k + 1) / parts;
                const auto start = juce::jmax ((juce::int64) 0, from - (k > 0 ? context + joint / 2 : 0));
                const auto end = juce::jmin (n, to + (k + 1 < parts ? context + joint / 2 : 0));
                const juce::String part = parts > 1 ? ", section " + juce::String (k + 1) + " of " + juce::String (parts) : juce::String();
                const auto shown = [&] (double p) { return scanShare + (1.0 - scanShare - midiShare) * ((double) k + p) / parts; };
                const double modelPart = sepShare / (sepShare + purifyShare);

                std::vector<std::shared_ptr<FloatFile>> raw;
                for (int j = 0; j < S; ++j)
                {
                    raw.push_back (FloatFile::create (out.work->file ("stem " + juce::String (j + 1) + ".raw")));
                    if (raw.back() == nullptr) return fail (diskFull());
                }
                StreamJob job;
                job.length = end - start;
                job.sampleRate = rate;
                job.work = out.work->get();
                job.threads = o.threads;
                job.model = model;
                job.room = room;
                job.read = [&] (juce::int64 at, int m, float* a, float* b) { return mixForModels (start + at, m, a, b); };
                job.write = [&] (int stem, const float* a, const float* b, int m)
                {
                    if (nonFinite (a, m) + nonFinite (b, m) > 0)
                    {
                        problem = notNumbers (stem, start + raw[(size_t) stem]->length());
                        return false;
                    }
                    return raw[(size_t) stem]->append (a, b, m);
                };
                job.progress = [&] (double p) { return step (shown (p * modelPart), "Separating (" + juce::String (o.quality == Quality::best ? "Best" : "Fast") + ")" + part); };
                const auto res = separate (job, o.quality, models);
                if (res.cancelled) return cancel();
                if (res.error.isNotEmpty()) return fail (problem.isNotEmpty() ? problem : res.error == "The disk is full" ? diskFull() : res.error);
                out.modelSeconds += res.seconds;
                out.modelAudio += (double) job.length / rate;
                const int threads = o.threads > 0 ? o.threads : juce::jlimit (1, 8, juce::SystemStats::getNumPhysicalCpus());
                out.workers = juce::jmin (threads, chunksIn ((double) job.length / rate, threads));

                const purify::Source whole { job.length, [&] (juce::int64 at, int m, float* a, float* b)
                {
                    // what is before or after this section's audio is silence to the cleaner, as the clip's own ends are
                    const auto begin = (int) juce::jlimit<juce::int64> (0, m, -at), stop = (int) juce::jlimit<juce::int64> (begin, m, job.length - at);
                    std::fill (a, a + begin, 0.0f); std::fill (b, b + begin, 0.0f);
                    std::fill (a + stop, a + m, 0.0f); std::fill (b + stop, b + m, 0.0f);
                    return stop <= begin || mixForCleaning (start + at + begin, stop - begin, a + begin, b + begin);
                } };
                std::vector<purify::Source> sources;
                for (auto& f : raw) sources.push_back ({ job.length, [f] (juce::int64 at, int m, float* a, float* b) { return f->read (at, m, a, b); } });
                purify::Options po;
                po.purity = o.purity;
                join.begin (start, from, to, k == 0, k + 1 == parts);
                purify::Cleaner cleaner (whole, sources, stems, rate, po, [&] (double p) { return step (shown (modelPart + p * (1.0 - modelPart)), "Cleaning the stems" + part); });
                const auto cleaned = cleaner.run ([&] (const float* const* x, int m) { return join.put (x, m); });
                if (cleaned == purify::End::cancelled) return cancel();
                if (cleaned == purify::End::failed) return fail (problem.isNotEmpty() ? problem : diskFull());
            }
            std::vector<double> energy;
            bool closed = true;
            for (auto& w : writers) { energy.push_back (w->energy); closed = w->close() && closed; }
            writers.clear();
            if (! closed) return fail (diskFull());
            if (written != n) return fail ("The stems came out " + juce::String (written) + " samples long, and the clip is " + juce::String (n) + ": nothing was placed.");

            out.midi.resize (out.files.size());
            if (o.toMidi)
                for (int j = 0; j < S; ++j)
                {
                    // a stem with next to nothing in it (30 dB under the clip) has no part to write down: its bleed would
                    // only make false notes
                    if (energy[(size_t) j] <= mixEnergy * 1.0e-3) continue;     // a silent clip's silent stems too
                    a2m::ClipStream stem;
                    auto file = out.files[(size_t) j];
                    stem.length = n; stem.channels = 2; stem.sampleRate = rate;
                    stem.open = [file]() -> a2m::ClipStream::Read
                    {
                        std::shared_ptr<juce::AudioFormatReader> reader (tonkori::wavReader (file));      // (null when the file has gone, with the disk it was on)
                        if (reader == nullptr) return {};
                        return [reader] (juce::int64 at, int m, float* const* to) { return reader->read (to, 2, at, m); };
                    };
                    auto trouble = std::make_shared<std::atomic<bool>> (false);
                    auto mono = stem.mono (trouble);
                    juce::int64 reached = 0;
                    const auto source = notes::MonoSource { mono.length, [&] (juce::int64 at, int m, float* to) { mono.read (at, m, to); reached = juce::jmax (reached, at + m); } };
                    const auto keepGoing = [&]
                    {
                        const double p = (j + juce::jlimit (0.0, 1.0, (double) reached / (double) n)) / S;
                        return step (1.0 - midiShare + midiShare * p, "Converting " + out.names[j] + " to MIDI");
                    };
                    if (! keepGoing() || ! a2m::convert (midiKindFor (out.names[j]), source, rate, out.midi[(size_t) j], keepGoing)) return cancel();
                    if (*trouble) return fail ("The finished " + out.names[j] + " stem could not be read back");
                }
            return step (1.0, "Done") ? out : cancel();
        }
        catch (const std::bad_alloc&) { return fail ("The Mac ran out of memory: nothing was placed."); }
        catch (const std::exception& e) { return fail (juce::String ("The stems could not be made: ") + e.what()); }
    }

    /** A file name that is free in the folder: "Name.wav", else "Name 2.wav" ... */
    inline juce::File freeFile (const juce::File& folder, const juce::String& name)
    {
        const auto clean = juce::File::createLegalFileName (name);
        auto f = folder.getChildFile (clean + ".wav");
        for (int k = 2; f.exists(); ++k) f = folder.getChildFile (clean + " " + juce::String (k) + ".wav");
        return f;
    }

    struct Placed
    {
        te::AudioTrack* group = nullptr;
        juce::Array<te::AudioTrack*> stemTracks, midiTracks;
        int notes = 0;
        juce::String error;
    };

    /** Puts the work in the session (inside the caller's undo transaction): the stem files moved into "Audio Files", a
        track per stem right under the clip's track, each with a clip where the clip played (same length, gain
        and fades), MIDI tracks under their stems, all inside a group named after the clip; the clip muted.
        The files are all moved before a track is made: when one cannot be, none stays and the session is as it was. */
    inline Placed place (te::AudioClipBase& clip, const a2m::ClipStream& source, const Separated& s)
    {
        Placed p;
        auto& edit = clip.edit;
        auto* srcTrack = dynamic_cast<te::AudioTrack*> (clip.getTrack());
        if (srcTrack == nullptr) { p.error = "the clip is not on an audio track"; return p; }
        const auto folder = consolidate::audioFolder (edit);
        const auto pos = clip.getPosition();
        std::vector<juce::File> files;
        for (size_t i = 0; i < s.files.size(); ++i)
        {
            files.push_back (freeFile (folder, clip.getName() + " - " + s.names[(int) i]));
            if (s.files[i].moveFileTo (files.back())) continue;
            p.error = "could not write " + files.back().getFullPathName() + ": nothing was placed";
            for (auto& f : files) f.deleteFile();
            return p;
        }
        const auto at = source.timing();
        te::Track* after = srcTrack;
        for (size_t i = 0; i < files.size(); ++i)
        {
            const auto name = clip.getName() + " - " + s.names[(int) i];
            const auto& file = files[i];
            auto t = edit.insertNewAudioTrack (te::TrackInsertPoint (srcTrack->getParentTrack(), after), nullptr);
            if (t == nullptr) { p.error = "could not make a track"; return p; }
            t->setName (srcTrack->getName() + " - " + s.names[(int) i]);
            auto c = t->insertWaveClip (name, file, { { pos.getStart(), pos.getEnd() }, te::TimeDuration() }, false);
            if (c != nullptr)
            {
                c->setGainDB (clip.getGainDB());
                c->setFadeIn (clip.getFadeIn());
                c->setFadeOut (clip.getFadeOut());
                if (std::abs (source.speed - 1.0) > 1.0e-9) c->setSpeedRatio (source.speed);
            }
            p.stemTracks.add (t.get());
            after = t.get();
            if (c != nullptr && ! s.midi.empty() && ! s.midi[i].empty())
            {
                if (auto* mc = a2m::apply (*c, midiKindFor (s.names[(int) i]), s.midi[i], at, nullptr, t->getName() + " MIDI"))
                {
                    p.notes += (int) s.midi[i].size();
                    if (auto* mt = dynamic_cast<te::AudioTrack*> (mc->getTrack())) { p.midiTracks.add (mt); after = mt; }
                }
            }
        }
        // one group for them all, named after the clip; the clip no longer plays on its own
        juce::Array<te::AudioTrack*> all (p.stemTracks);
        all.addArray (p.midiTracks);
        if ((p.group = groups::group (edit, all)) != nullptr) p.group->setName (clip.getName() + " stems");
        clip.setMuted (true);
        return p;
    }
}
