#pragma once

#include <JuceHeader.h>
#include "stems/Separator.h"
#include "util/MemoryGuard.h"
#include "llm/LlmMachine.h"

/*  What Separate Stems will take, worked out before it starts: memory, disk and time, from the length, the quality and
    the purity. (28 Dec 2026: a long clip was begun without a look, and took 129 GB on a 32 GB Mac.)

    Memory goes with the number of chunks in the models at once, not with the length: so that number is fitted to the
    Mac. Disk goes with the length: a clip's stems wait in working files until they are cleaned and joined. Where that
    does not fit, the work can be done in sections, whose working files go as each is done. */

namespace tonkori::stems
{
    struct SeparateOptions
    {
        Quality quality = Quality::fast;
        double purity = 0.6;
        bool residual = true;       // a Residual track (what neither the separator nor the gates gave a stem)
        bool toMidi = false;
        int threads = 0;            // chunks in the models at once; 0 = all cores, at most 8
        double section = 0;         // seconds of the clip worked at a time; 0 = the whole of it
    };

    /** The machine the work would run on. */
    struct Machine
    {
        juce::int64 memory = 0;             // what it has
        juce::int64 available = 0;          // not used by any program (0: not known)
        juce::int64 held = 0;               // what Tonkori holds already
        juce::int64 disk = 0;               // free, where the stems go
        juce::String diskName;
        int cores = 1;
    };

    /** This machine, with the disk of `folder`. The self-tests put another here. */
    inline std::function<Machine (const juce::File& folder)>& machine()
    {
        static std::function<Machine (const juce::File&)> f = [] (const juce::File& folder)
        {
            Machine m;
            memory::handBack();                 // what the last job left with the allocator is not held
            m.memory = memory::total()();
            m.available = llm::memoryNow().available;
            m.held = (juce::int64) perf::memoryBytes();
            m.disk = folder.getBytesFreeOnVolume();
            m.diskName = folder.getVolumeLabel();
            m.cores = juce::SystemStats::getNumPhysicalCpus();
            return m;
        };
        return f;
    }

    /** How fast this Mac separates: seconds of one worker's time for a second of audio. The first guess is the build Mac's
        (an M1); each run puts this Mac's own in its place. */
    struct Pace
    {
        double fast = 5.0, best = 20.0;     // in the models
        double rest = 0.02;                 // reading, cleaning and writing: seconds for a second of one stem, with all cores
        bool measured = false;

        double of (Quality q) const { return q == Quality::best ? best : fast; }
        /** Eight workers are not eight times as fast as one: they share the memory's speed. */
        static double speedOf (int workers) { return std::pow ((double) juce::jmax (1, workers), 0.85); }
        static double measuredPace (double seconds, double audioSeconds, int workers) { return seconds * speedOf (workers) / juce::jmax (0.001, audioSeconds); }
    };

    struct ClipLength { juce::int64 samples = 0; double rate = 48000.0; double seconds() const { return rate > 0 ? (double) samples / rate : 0.0; } };

    /** One way of doing the job. */
    struct Way
    {
        bool fits = false;
        double section = 0;                 // seconds; 0 = each clip whole
        juce::int64 diskWorking = 0;        // the most the disk holds at any time
        double seconds = 0;                 // how long it takes
    };

    struct Plan
    {
        double audioSeconds = 0;
        int threads = 1;                    // chunks in the models at once
        juce::int64 memory = 0;             // what the job takes, over what the app holds already
        bool memoryFits = false;
        juce::int64 diskAfter = 0;          // the stems that stay
        Way whole, sections;
        Machine on;

        bool fits() const { return whole.fits; }
        bool canRun() const { return whole.fits || sections.fits; }
        const Way& way() const { return whole.fits ? whole : sections; }
    };

    namespace plan
    {
        inline constexpr juce::int64 megabyte = 1024 * 1024;
        /** What the job takes whatever its length and the number of chunks: the cleaning and the finished stems (measured: 0.2 GB
            with six), and what a Mac keeps aside while the models run (about 1.2 GB, see bytesPerWorker). */
        inline constexpr juce::int64 besides = 1400 * megabyte;
        /** The most one chunk at a time has been measured to take on a Mac (3.0 to 3.3 GB). The figure that is shown has a margin
            over it; whether a job is refused goes by this, or a small Mac would be refused what it can do. (The guard is there if
            it ever took more.) */
        inline constexpr juce::int64 oneChunk = 3300 * megabyte;
        /** Left free on the disk, so that the session can still be saved. */
        inline constexpr juce::int64 diskSpare = 1024 * megabyte;
        /** What a section hears on each side of itself, and how long two sections crossfade. */
        inline constexpr double context = 4.0, joint = 1.0;
        inline constexpr double sectionMinutes[] = { 30, 20, 10, 5, 2, 1 };

        /** In how many equal sections a clip is worked. */
        inline int sectionsIn (double seconds, double section) { return section <= 0 ? 1 : juce::jmax (1, (int) std::ceil (seconds / section - 1.0e-9)); }

        inline juce::int64 stereoBytes (double seconds, double rate) { return (juce::int64) std::ceil (seconds * rate) * 2 * (juce::int64) sizeof (float); }

        /** What the disk holds while a stretch of a clip is worked: its audio at the models' rate and its stems, then the
            stems and what they become. */
        inline juce::int64 working (double seconds, double rate, int stems, juce::int64 finished)
        {
            const auto raw = stereoBytes (seconds, rate) * stems;
            return raw + juce::jmax (stereoBytes (seconds, 44100.0), finished);
        }
    }

    /** What separating these clips takes on this machine, and whether it fits. */
    inline Plan planFor (const std::vector<ClipLength>& clips, const SeparateOptions& o, const Machine& m, const Pace& pace = {})
    {
        Plan p;
        p.on = m;
        const int stems = stemNames (o.quality).size(), tracks = stems + (o.residual ? 1 : 0);
        double longest = 0;
        for (auto& c : clips) { p.audioSeconds += c.seconds(); longest = juce::jmax (longest, c.seconds()); }

        // memory: as many workers as fit under what the guard allows (util/MemoryGuard.h), and in what other programs leave
        const auto limit = memory::limitFor (m.memory, m.held);
        const auto fixed = bytesPerModel + plan::besides;
        auto room = limit - m.held - fixed;
        if (m.available > 0) room = juce::jmin (room, juce::jmax (bytesPerWorker, m.available - fixed - 1024 * plan::megabyte));
        const int most = juce::jlimit (1, 8, m.cores);
        p.threads = (int) juce::jlimit<juce::int64> (1, most, room / bytesPerWorker);
        const int workers = juce::jmin (p.threads, juce::jmax (1, chunksIn (longest, p.threads)));
        p.memory = fixed + workers * bytesPerWorker;
        p.memoryFits = m.memory <= 0 || m.held + juce::jmin (p.memory, plan::oneChunk) <= limit;

        // disk: whole clips first, then the longest sections that fit
        for (auto& c : clips) p.diskAfter += plan::stereoBytes (c.seconds(), c.rate) * tracks;
        const auto wayWith = [&] (double section)
        {
            Way w;
            w.section = section;
            juce::int64 done = 0;
            double models = 0, rest = 0;
            for (auto& c : clips)
            {
                const auto whole = plan::stereoBytes (c.seconds(), c.rate) * tracks;
                const int parts = plan::sectionsIn (c.seconds(), section);
                if (parts == 1)
                {
                    w.diskWorking = juce::jmax (w.diskWorking, done + plan::working (c.seconds(), c.rate, stems, whole));
                    models += juce::jmax (8.0, c.seconds());        // the models work in pieces of eight seconds
                }
                else
                {
                    const double heard = c.seconds() / parts + 2 * plan::context + plan::joint;
                    w.diskWorking = juce::jmax (w.diskWorking, done + whole + plan::working (heard, c.rate, stems, 0));
                    models += heard * parts;
                }
                done += whole;
                rest += c.seconds() * stems;
            }
            w.seconds = models * pace.of (o.quality) / Pace::speedOf (workers) + rest * pace.rest * (o.toMidi ? 2.0 : 1.0);
            w.fits = p.memoryFits && w.diskWorking + plan::diskSpare <= m.disk;
            return w;
        };
        p.whole = wayWith (0);
        if (! p.whole.fits)
            for (const auto minutes : plan::sectionMinutes)
            {
                p.sections = wayWith (minutes * 60.0);
                if (p.sections.fits) break;
            }
        return p;
    }

    namespace plan
    {
        /** "3 h 20 min", "12 min", "40 s": as near as an estimate is. */
        inline juce::String time (double seconds)
        {
            if (seconds < 90) return juce::String (juce::jmax (1, juce::roundToInt (seconds < 20 ? seconds : std::round (seconds / 5.0) * 5.0))) + " s";
            const int minutes = juce::roundToInt (seconds / 60.0);
            if (minutes < 60) return juce::String (minutes) + " min";
            const int near = minutes < 600 ? (minutes + 2) / 5 * 5 : (minutes + 15) / 30 * 30;
            return juce::String (near / 60) + " h" + (near % 60 > 0 ? " " + juce::String (near % 60) + " min" : juce::String());
        }

        inline juce::String minutesOf (double section) { const int n = juce::roundToInt (section / 60.0); return juce::String (n) + (n == 1 ? " minute" : " minutes"); }
    }

    /** What the dialog says of the job: what it takes, and if it does not fit, why, and what sections would do. */
    inline juce::String wordsFor (const Plan& p, const Pace& pace)
    {
        using memory::amount;
        const auto& w = p.canRun() ? p.way() : p.whole;
        const auto disk = p.on.diskName.isNotEmpty() ? "\"" + p.on.diskName + "\"" : juce::String ("the disk");
        juce::String s;
        s << "Length: " << plan::time (p.audioSeconds) << "\n"
          << "Memory: up to " << amount (p.on.held + p.memory) << " of this Mac's " << amount (p.on.memory) << "\n"
          << "Disk: " << amount (w.diskWorking) << " while it works, " << amount (p.diskAfter) << " after; " << amount (p.on.disk) << " free\n"
          << "Time: about " << plan::time (w.seconds) << (pace.measured ? "" : " (a first guess: after one run it knows this Mac)");
        if (p.whole.fits) return s;
        s << "\n\n";
        if (! p.memoryFits)
            s << "This won't fit in memory: Tonkori holds " << amount (p.on.held) << " with this session open and the work needs " << amount (p.memory)
              << " more. Save, close the session, and separate the clip in a new one.";
        else if (p.sections.fits)
            s << "The whole clip at once won't fit: it needs " << amount (p.whole.diskWorking + plan::diskSpare) << " free on " << disk
              << ". In sections of " << plan::minutesOf (p.sections.section) << ", joined with crossfades, it fits.";
        else
            s << "This won't fit, not even in sections: it needs " << amount (p.sections.diskWorking + plan::diskSpare) << " free on " << disk
              << ". Free some space, choose Fast, or separate a shorter clip.";
        return s;
    }
}
