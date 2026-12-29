// Self-test group 242: Detect Tempo, Warp, and offline Time and Pitch on clips of any length (and what listens for attacks as
// they do: warp markers on the attacks, Tab to Transient, Beat Detective). Until 28 Dec 2026 each held the whole file in
// memory, twice or more, and Detect Tempo did so on the message thread, with no Cancel and no guard. What they give is held to
// Build 81's own code (StretchBuild81.h).
#include "../src/model/TempoWarp.h"
#include "../src/model/TimePitch.h"
#include "../src/model/BeatDetective.h"
#include "../src/ui/ProgressJob.h"
#include "StretchBuild81.h"

namespace stretchlongtest
{
    namespace tp = tonkori::tempo;
    namespace ti = tonkori::timepitch;
    namespace a2m = tonkori::a2m;
    using stemslongtest::Peak;
    using stemslongtest::settle;
    using stemslongtest::longRuns;
    using stemslongtest::gigabytes;
    using tonkori::numbers::fixed;

    /** Music with a beat: 120 a minute, stereo, `seconds` of it. */
    inline juce::AudioBuffer<float> music (double seconds, double fs, double bpm = 120.0)
    {
        juce::AudioBuffer<float> b (2, (int) (seconds * fs));
        const double beat = 60.0 / bpm;
        for (int i = 0; i < b.getNumSamples(); ++i)
        {
            const double t = i / fs, u = std::fmod (t, beat), tw = juce::MathConstants<double>::twoPi;
            const double kick = 0.5 * std::sin (tw * 55.0 * u + 5.0 * std::exp (-u * 40.0)) * std::exp (-u * 14.0);
            const double pad = 0.08 * (std::sin (tw * 220.0 * t) + std::sin (tw * 277.2 * t) + 0.5 * std::sin (tw * 3300.0 * t));
            b.setSample (0, i, (float) (kick + pad + 0.02 * stemslongtest::noiseAt (i, 5)));
            b.setSample (1, i, (float) (kick - 0.7 * pad + 0.02 * stemslongtest::noiseAt (i, 6)));
        }
        return b;
    }

    /** A file of any length: the music, over and over. */
    inline juce::File longFile (const juce::File& dir, const juce::AudioBuffer<float>& b, double fs, double minutes)
    {
        const auto f = dir.getChildFile ("Long " + fixed (minutes, 0) + ".wav");
        tonkori::FloatWav w (f, fs, 2);
        const auto total = (juce::int64) (minutes * 60.0 * fs);
        for (juce::int64 at = 0; at < total;)
        {
            const int n = (int) juce::jmin ((juce::int64) b.getNumSamples(), total - at);
            w.write (b.getArrayOfReadPointers(), n);
            at += n;
        }
        w.close();
        return f;
    }

    inline juce::int64 samplesIn (const juce::File& f)
    {
        auto stream = f.createInputStream();
        if (stream == nullptr) return -1;
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::AudioFormatReader> r (wav.createReaderFor (stream.release(), true));
        return r != nullptr ? r->lengthInSamples : -1;
    }

    /** The worst difference between two pieces, in dBFS; 0 when their lengths differ. */
    inline double difference (const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b)
    {
        if (a.getNumSamples() != b.getNumSamples() || a.getNumChannels() != b.getNumChannels() || a.getNumSamples() == 0) return 0.0;
        double worst = 0;
        for (int c = 0; c < a.getNumChannels(); ++c)
            for (int i = 0; i < a.getNumSamples(); ++i) worst = juce::jmax (worst, (double) std::abs (a.getSample (c, i) - b.getSample (c, i)));
        return juce::Decibels::gainToDecibels (worst, -300.0);
    }

    inline std::vector<tp::Marker> someMarkers() { return { { 1.0, 1.0 }, { 2.5, 2.9 }, { 4.0, 4.1 }, { 6.0, 6.6 } }; }

    //==============================================================================
    // the same result as Build 81
    inline void asBefore()
    {
        bool same = true;
        juce::String said;
        for (const double fs : { 48000.0, 96000.0 })
            for (const double bpm : { 120.0, 93.0 })
            {
                const auto b = music (30.0, fs, bpm);
                const auto now = tp::detect (b.getReadPointer (0), b.getNumSamples(), fs);
                const auto before = build81::tempo::detect (b.getReadPointer (0), b.getNumSamples(), fs);
                same = same && now.bpm == before.bpm && now.firstBeat == before.firstBeat && now.confidence == before.confidence && std::abs (now.bpm - bpm) < 0.3;
                said << (said.isEmpty() ? "" : ", ") << fixed (now.bpm, 2) << " and " << fixed (before.bpm, 2);
            }
        check (same, "Detect Tempo gives what Build 81 gave, to the last bit (" + said + ")");

        const double fs = 48000.0;
        const auto b = music (8.0, fs);
        const double warp = difference (tp::renderWarp (b, fs, someMarkers()), build81::tempo::renderWarp (b, fs, someMarkers()));
        check (warp <= -140.0, "Warp gives what Build 81 gave (differs by " + fixed (warp, 0) + " dBFS at the most)");
        juce::String each;
        double worst = -300.0;
        for (int q = 0; q <= 2; ++q)
        {
            ti::Settings s;
            s.stretch = 1.37; s.semitones = -2.0; s.quality = q;
            const double d = difference (ti::render (b, fs, s), build81::timepitch::render (b, fs, s));
            worst = juce::jmax (worst, d);
            each << (q > 0 ? ", " : "") << fixed (d, 0);
        }
        check (worst <= -140.0, "Time and Pitch gives what Build 81 gave, in Good, Better and Best (differs by " + each + " dBFS at the most)");
    }

    //==============================================================================
    // the same memory for any length
    inline void anyLength (te::Engine& engine, const juce::File& dir)
    {
        const double fs = 48000.0;
        const auto b = music (20.0, fs);
        auto& fm = engine.getAudioFileFormatManager().readFormatManager;

        // Detect Tempo, a film's length every time: it takes seconds
        for (const double minutes : { 1.0, 10.0, 120.0 })
        {
            a2m::ClipStream clip;
            clip.length = (juce::int64) (minutes * 60.0 * fs);
            clip.channels = 2;
            clip.sampleRate = fs;
            clip.open = [&b]() -> a2m::ClipStream::Read
            {
                return [&b] (juce::int64 at, int n, float* const* to)
                {
                    for (int c = 0; c < 2; ++c) { auto* x = b.getReadPointer (c); for (int i = 0; i < n; ++i) to[c][i] = x[(at + i) % b.getNumSamples()]; }
                    return true;
                };
            };
            tp::Estimate est;
            const auto t0 = juce::Time::getMillisecondCounterHiRes();
            double last = t0, gap = 0, furthest = 0;
            bool forward = true;
            settle();
            Peak peak;
            const bool ran = tp::detect (clip, est, [&] (double p)
            {
                const auto now = juce::Time::getMillisecondCounterHiRes();
                gap = juce::jmax (gap, now - last);
                last = now;
                forward = forward && p >= furthest && p <= 1.0;
                furthest = p;
                return true;
            });
            const double most = peak.overStart(), took = (last - t0) / 1000.0;
            check (ran && std::abs (est.bpm - 120.0) < 0.5 && most < 0.25 && gap < 1000.0 && forward,
                   "Detect Tempo on " + fixed (minutes, 0) + " min: " + fixed (est.bpm, 2) + " BPM, " + fixed (most * 1024.0, 0) + " MB (Build 81: " + fixed (minutes * 60 * fs * (12.0 + 1025.0 * 4.0 / 256.0) / 1.0737e9, 1)
                       + " GB), " + fixed (took, 1) + " s, and it asks whether to go on every " + fixed (gap / 1000.0, 2) + " s at the longest");
        }

        // the stretchers, from a file to a file. (Better works out the whole stretch in one go when it has studied the file: 1.2 s
        // for two hours, on Linux.)
        std::vector<double> lengths { 1.0, longRuns() ? 10.0 : 3.0 };
        if (juce::SystemStats::getEnvironmentVariable ("TONKORI_FILM", {}) == "1") lengths.push_back (120.0);
        const auto folder = dir.getChildFile ("Stretch long");
        folder.deleteRecursively();
        folder.createDirectory();
        struct Way { const char* name; std::function<tonkori::stretch::Result (const juce::File&, const juce::File&, tonkori::stretch::Progress)> render; double ratio; };
        const auto pitch = [&fm] (int quality)
        {
            return [&fm, quality] (const juce::File& from, const juce::File& to, tonkori::stretch::Progress p)
            {
                ti::Plan plan;
                plan.original = from; plan.dest = to;
                plan.settings.stretch = 1.1; plan.settings.semitones = 1.0; plan.settings.quality = quality;
                return ti::renderFile (plan, fm, p);
            };
        };
        const Way ways[] = {
            { "Warp", [&fm] (const juce::File& from, const juce::File& to, tonkori::stretch::Progress p)
                {
                    // a marker every two seconds of it, each a little out, as after Quantise
                    tp::WarpPlan plan;
                    plan.original = from; plan.dest = to; plan.identity = false;
                    const double seconds = (double) samplesIn (from) / 48000.0;
                    for (double t = 1.0; t < seconds - 1.0; t += 2.0) plan.markers.push_back ({ t, t + 0.03 * std::sin (t) });
                    return tp::renderWarpFile (plan, fm, p);
                }, 1.0 },
            { "Time and Pitch, Best", pitch (2), 1.1 },
            { "Time and Pitch, Better", pitch (1), 1.1 } };
        const auto only = juce::SystemStats::getEnvironmentVariable ("TONKORI_STRETCH_WAY", {});       // one of them alone
        for (auto& w : ways)
        {
            if (only.isNotEmpty() && ! juce::String (w.name).contains (only)) continue;
            double one = 0;
            for (const double minutes : lengths)
            {
                const auto from = longFile (folder, b, fs, minutes), to = folder.getChildFile ("Made.wav");
                double last = juce::Time::getMillisecondCounterHiRes(), gap = 0;
                const auto t0 = last;
                settle();
                Peak peak;
                const auto r = w.render (from, to, [&] (double)
                {
                    const auto now = juce::Time::getMillisecondCounterHiRes();
                    gap = juce::jmax (gap, now - last);
                    last = now;
                    return true;
                });
                const double most = peak.overStart(), took = (juce::Time::getMillisecondCounterHiRes() - t0) / 1000.0;
                if (minutes == 1.0) one = most;
                const auto wants = (juce::int64) std::llround (minutes * 60.0 * fs * w.ratio);
                const auto got = samplesIn (to);
                check (r && std::abs (got - wants) < (juce::int64) (0.05 * fs) && (w.ratio == 1.0 || got == wants) && most < 0.3 && most < one + 0.1 && gap < 2000.0,
                       juce::String (w.name) + " on " + fixed (minutes, 0) + " min: " + fixed (most * 1024.0, 0) + " MB (Build 81: " + fixed (minutes * 60 * fs * 8.0 * (1.0 + w.ratio) / 1.0737e9, 2) + " GB), " + fixed (took, 1)
                           + " s, and it asks whether to go on every " + fixed (gap / 1000.0, 2) + " s at the longest" + (r.why.isNotEmpty() ? "; " + r.why : juce::String()));
                to.deleteFile();
                from.deleteFile();
            }
        }
        folder.deleteRecursively();
    }

    //==============================================================================
    // stopped, or failed: nothing stays, and why is said
    inline void stopped (te::Engine& engine, const juce::File& dir)
    {
        const double fs = 48000.0;
        auto& fm = engine.getAudioFileFormatManager().readFormatManager;
        const auto folder = dir.getChildFile ("Stretch stop");
        folder.deleteRecursively();
        folder.createDirectory();
        const auto b = music (20.0, fs);
        const auto from = longFile (folder, b, fs, 1.0);
        ti::Plan plan;
        plan.original = from;
        plan.dest = folder.getChildFile ("Made.wav");
        plan.settings.stretch = 1.2;
        double slowest = 0;
        bool clean = true;
        int stops = 0;
        for (const double at : { 0.0, 0.15, 0.31, 0.6, 0.95 })
            for (const int quality : { 0, 2 })
            {
                plan.settings.quality = quality;
                double pressed = 0;
                const auto r = ti::renderFile (plan, fm, [&] (double p) { if (p >= at && pressed == 0) pressed = juce::Time::getMillisecondCounterHiRes(); return p < at; });
                slowest = juce::jmax (slowest, juce::Time::getMillisecondCounterHiRes() - pressed);
                stops += r.cancelled ? 1 : 0;
                clean = clean && ! r && r.why.isEmpty() && folder.getNumberOfChildFiles (juce::File::findFiles) == 1;
            }
        check (stops == 10 && clean && slowest < 2000.0, "Time and Pitch cancelled at " + juce::String (stops) + " points: stopped within " + fixed (slowest / 1000.0, 2) + " s, and nothing of the new file stays");

        // the disk fills up in the middle (files here may grow to 8 MB, as if it were full)
        {
            struct rlimit was {};
            ::getrlimit (RLIMIT_FSIZE, &was);
            auto* old = std::signal (SIGXFSZ, SIG_IGN);
            auto now = was;
            now.rlim_cur = 8 * 1024 * 1024;
            ::setrlimit (RLIMIT_FSIZE, &now);
            plan.settings.quality = 0;
            const auto r = ti::renderFile (plan, fm);
            ::setrlimit (RLIMIT_FSIZE, &was);
            std::signal (SIGXFSZ, old);
            check (! r && ! r.cancelled && r.why.contains ("could not be written") && folder.getNumberOfChildFiles (juce::File::findFiles) == 1, "A disk that fills up in the middle: said, and nothing stays (" + r.why + ")");
        }
        const auto noise = folder.getChildFile ("Not audio.wav");
        noise.replaceWithText ("this is not audio");
        plan.original = noise;
        const auto r = ti::renderFile (plan, fm);
        check (! r && r.why.contains ("Not audio.wav") && ! plan.dest.existsAsFile(), "A file that cannot be read: said by its name (" + r.why + ")");
        folder.deleteRecursively();
    }

    //==============================================================================
    // in a session: what a cancelled warp leaves, and attacks where they are heard
    inline void inSession (te::Engine& engine, const juce::File& dir)
    {
        const double fs = 48000.0;
        const auto folder = dir.getChildFile ("Stretch session");
        folder.deleteRecursively();
        folder.createDirectory();
        const auto file = folder.getChildFile ("Clicks.wav");
        {
            const auto b = tempotest::clicks (fs, 4.0, { 0.5, 1.0, 2.0, 3.0 });
            tonkori::FloatWav w (file, fs, 2);
            w.write (b.getArrayOfReadPointers(), b.getNumSamples());
            w.close();
        }
        folder.getChildFile ("Stretch.tki").create();
        auto edit = te::createEmptyEdit (engine, folder.getChildFile ("Stretch.tki"));
        edit->ensureNumberOfAudioTracks (1);
        auto* track = te::getAudioTracks (*edit)[0];
        auto clip = track->insertWaveClip ("Clicks", file, { { te::TimePosition::fromSeconds (10.0), te::TimePosition::fromSeconds (14.0) }, te::TimeDuration() }, false);
        auto& um = edit->getUndoManager();
        const auto places = [] (const std::vector<double>& t) { juce::String s; for (auto x : t) s << (s.isEmpty() ? "" : ", ") << fixed (x, 2); return s; };
        const auto near = [] (const std::vector<double>& got, std::vector<double> wants)
        {
            bool ok = got.size() == wants.size();
            for (size_t i = 0; ok && i < got.size(); ++i) ok = std::abs (got[i] - wants[i]) < 0.02;
            return ok;
        };
        const auto plain = tp::attackTimes (*clip);
        check (near (plain, { 10.5, 11.0, 12.0, 13.0 }), "Tab to Transient's attacks: " + places (plain));

        // a warp the clip plays, then one that is cancelled
        um.beginNewTransaction ("Warp");
        for (const double t : { 0.0, 1.0, 2.0, 4.0 }) tp::addMarker (*clip, t, &um);
        tp::moveMarkerToEditTime (*clip, 1, 11.4, &um);
        const bool warped = tp::applyWarp (*clip, folder.getChildFile ("Warped Audio"));
        const auto playing = clip->getOriginalFile();
        const auto held = clip->state.getProperty (tp::warpProp).toString();
        const auto after = tp::attackTimes (*clip);
        check (warped && near (after, { 10.7, 11.4, 12.0, 13.0 }), "and on a warped clip they are where the warp plays them: " + places (after) + " (they were where the original had them)");
        um.beginNewTransaction ("Warp");
        tp::moveMarkerToEditTime (*clip, 1, 10.8, &um);
        {
            const auto plan = tp::planWarp (*clip, folder.getChildFile ("Warped Audio"));
            const auto r = tp::renderWarpFile (plan, engine.getAudioFileFormatManager().readFormatManager, [] (double p) { return p < 0.5; });
            if (! r) tp::keepWarp (*clip);
            check (r.cancelled && clip->state.getProperty (tp::warpProp).toString() == held && clip->getOriginalFile() == playing && ! plan.dest.existsAsFile(),
                   "A warp that is cancelled: the clip plays what it did, and its markers are where that audio has them");
        }
        um.undo();
        um.undo();
        check (tp::markers (*clip).empty() && clip->getOriginalFile() == file && ! clip->state.hasProperty (tp::warpPlayedProp), "and Undo goes back to the clip without a warp");
        um.beginNewTransaction ("Warp");
        tp::addMarkersAtTransients (*clip);
        tp::finishWarp (*clip, tp::planWarp (*clip, folder));
        const auto loose = tp::markers (*clip).size();
        tp::moveMarkerToEditTime (*clip, 1, 11.2, &um);
        tp::keepWarp (*clip);
        bool still = loose == 4;
        for (auto& m : tp::markers (*clip)) still = still && std::abs (m.source - m.target) < 1.0e-9;
        check (still, "A first warp that is cancelled: the four markers stay, none of them moved");
        tp::clearWarp (*clip);

        // another speed, and backwards
        {
            const auto b = music (30.0, fs, 100.0);
            const auto beat = folder.getChildFile ("Beat.wav");
            tonkori::FloatWav w (beat, fs, 2);
            w.write (b.getArrayOfReadPointers(), b.getNumSamples());
            w.close();
            auto fast = track->insertWaveClip ("Beat", beat, { { te::TimePosition::fromSeconds (20.0), te::TimePosition::fromSeconds (40.0) }, te::TimeDuration() }, false);
            fast->setSpeedRatio (1.25);
            a2m::ClipStream s;
            tp::Estimate est;
            const bool read = a2m::ClipStream::of (*fast, s) && tp::detect (s, est);
            check (read && std::abs (est.bpm - 125.0) < 0.5, "Detect Tempo on a clip played a quarter faster: " + fixed (est.bpm, 2) + " BPM, as it is heard (the file has 100)");
        }
        auto back = track->insertWaveClip ("Back", file, { { te::TimePosition::fromSeconds (50.0), te::TimePosition::fromSeconds (54.0) }, te::TimeDuration() }, false);
        back->setIsReversed (true);
        const auto turned = tp::attackTimes (*back);
        check (near (turned, { 51.0, 52.0, 53.0, 53.5 }), "Tab to Transient on a reversed clip goes to the attacks as they are heard: " + places (turned));
        back = nullptr;                                                         // (before the session they are in)
        clip = nullptr;
        edit = nullptr;
        folder.deleteRecursively();
    }

    //==============================================================================
    // Detect Tempo and the others that listen: under the guard, with Cancel, once they are long
    inline void watched()
    {
        namespace mem = tonkori::memory;
        const auto wasTotal = mem::total();
        const auto wasSay = mem::say();
        juce::String said;
        mem::say() = [&] (const juce::String& why) { said = why; };
        const auto held = (juce::int64) tonkori::perf::memoryBytes();
        const auto all = (held + (juce::int64) 512 * 1024 * 1024) * 100 / 75;
        mem::total() = [all] { return all; };
        std::vector<std::vector<char>> taken;
        const auto runaway = [&] (std::function<bool (double)> progress)
        {
            for (int k = 0; k < 192; ++k)
            {
                if (progress && ! progress (k / 192.0)) return false;
                taken.emplace_back ((size_t) 16 * 1024 * 1024);
                for (size_t i = 0; i < taken.back().size(); i += 512) taken.back()[i] = (char) (i * 31 + (size_t) k);
                juce::Thread::sleep (8);
            }
            return true;
        };
        const bool ran = tonkori::runListening ("Detecting the tempo...", 7200.0, runaway);
        const double most = (double) taken.size() * 16.0 / 1024.0;
        taken.clear();
        taken.shrink_to_fit();
        mem::total() = wasTotal;
        mem::say() = wasSay;
        check (! ran && most < 1.5 && said.contains ("Detecting the tempo") && said.contains ("was stopped"), "Detect Tempo is under the guard: one that took memory without end was stopped at " + fixed (most, 2) + " GB, and the reason said");

        const auto here = juce::Thread::getCurrentThreadId();
        bool direct = false, apart = false;
        const bool shortRan = tonkori::runListening ("Detecting the tempo...", 30.0, [&] (std::function<bool (double)> p) { direct = juce::Thread::getCurrentThreadId() == here && ! p; return true; });
        const bool longRan = tonkori::runListening ("Detecting the tempo...", 600.0, [&] (std::function<bool (double)> p) { apart = juce::Thread::getCurrentThreadId() != here && p && p (0.5); return true; });
        check (shortRan && direct && longRan && apart, "A short clip is listened to at once; a long one behind a progress window, with the app alive");

        // none of them reads a whole file into memory again
        const auto src = juce::File (TONKORI_SOURCE_DIR).getChildFile ("src");
        juce::StringArray whole;
        for (auto* name : { "model/TempoWarp.h", "model/TimePitch.h", "model/StretchFile.h", "model/BeatDetective.h", "midi/ClipStream.h", "midi/ConvertToMidi.h", "stems/SeparateStems.h" })
            for (auto& line : juce::StringArray::fromLines (src.getChildFile (name).loadFileAsString()))
                if (line.contains ("AudioBuffer") && line.contains ("lengthInSamples")) whole.add (name);
        check (whole.isEmpty(), "None of the clip tools holds a whole file in memory" + (whole.isEmpty() ? juce::String() : ": " + whole.joinIntoString (", ")));
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        const auto part = juce::SystemStats::getEnvironmentVariable ("TONKORI_STRETCH_PART", {});       // one part alone, while working on it
        if (part.isEmpty() || part == "length")  anyLength (engine, dir);
        if (part.isEmpty() || part == "before")  asBefore();
        if (part.isEmpty() || part == "stop")    stopped (engine, dir);
        if (part.isEmpty() || part == "session") inSession (engine, dir);
        if (part.isEmpty() || part == "guard")   watched();
    }
}
