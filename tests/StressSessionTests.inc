// Included by EngineSelfTest.cpp: group 201 (Branch 1, the smoothness pass), the 128-track stress session
// (src/engine/StressSession.h; docs/AUDIT-SPEED.md, section 4.3). Written before the session is made: its shape, that it
// plays, and that it saves and opens again the same. A one-minute version keeps the group quick; the benchmark plays
// the full ten minutes.

#include "../src/engine/StressSession.h"
#include "../src/engine/SpeedCheck.h"
#include "../src/engine/PerfWatch.h"

namespace speedquiet
{
    /** How long a message posted now waits before it runs, in ms (10 s at most). */
    inline double latencyMs()
    {
        auto ran = std::make_shared<std::atomic<bool>> (false);
        juce::MessageManager::callAsync ([ran] { ran->store (true); });
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        while (! ran->load() && juce::Time::getMillisecondCounterHiRes() - t0 < 10000.0) juce::MessageManager::getInstance()->runDispatchLoopUntil (5);
        return juce::Time::getMillisecondCounterHiRes() - t0;
    }

    /** Each speed group leaves the message thread free behind it: the groups after these click buttons and wait 240 ms
        for the click to land (on the Mac, group 141's click did not land once, after these groups ran). */
    inline void leavesTheMessageThreadFree (const char* group, te::Engine& engine)
    {
        const double ms = latencyMs();
        const int jobs = engine.getBackgroundJobs().getNumJobs();
        std::cout << "        message thread after group " << group << ": a message posted ran after " << juce::String (ms, 1) << " ms; "
                  << jobs << " background jobs running; the process holds " << juce::roundToInt ((double) tonkori::perf::memoryBytes() / 1048576.0) << " MB" << std::endl;
        // 200 ms: under the 240 ms the groups after wait for a click to land. The backlog this catches was 2.7 to 5 s; an
        // ordinary paint or timer ahead of the message has taken up to 101 ms (Linux, run under a virtual screen), so
        // 100 ms failed by chance
        check (ms < 200.0, juce::String ("Group ") + group + " leaves the message thread free: a message posted after it runs within 200 ms (" + juce::String (ms, 1) + " ms)");
        // and the engine's background work (files read, proxies and thumbnails made): it takes the cores from the groups after
        // (on the Mac, group 156's buffer, built on the message thread, was not ready in its 400 ms once, after these groups)
        check (jobs == 0, juce::String ("Group ") + group + " leaves no background work running (" + juce::String (jobs) + " jobs)");
    }
}

namespace stresstest
{
    namespace ss = tonkori::stress;

    inline juce::String counts (const ss::Made& m)
    {
        return juce::String (m.audio) + " audio, " + juce::String (m.midi) + " MIDI, " + juce::String (m.buses) + " buses, " + juce::String (m.groups) + " groups; "
               + juce::String (m.audioClips) + " audio clips (" + juce::String (m.filled) + " tracks filled), " + juce::String (m.midiClips) + " MIDI clips (" + juce::String (m.notes) + " notes); "
               + juce::String (m.inserts) + " inserts (" + juce::String (m.echoes) + " echoes), " + juce::String (m.sends) + " sends; "
               + juce::String (m.automatedTracks) + " tracks automated (" + juce::String (m.automationPoints) + " points), " + juce::String (m.markers) + " markers; "
               + juce::String (m.seconds, 1) + " s";
    }

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        {
            const auto blank = ss::count (*te::createEmptyEdit (engine, dir.getChildFile ("stress-empty.tracktionedit")));
            check (blank.channels() <= 1 && blank.audioClips == 0 && blank.inserts == 0 && blank.sends == 0 && blank.groups == 0,
                   "Stress session: a new session holds none of it (its one empty track at most)");
        }

        ss::Spec spec;
        spec.minutes = 1.0;
        spec.clipSeconds = 10.0;
        const auto folder = dir.getChildFile ("Stress Material");
        folder.deleteRecursively();
        const auto file = dir.getChildFile ("Stress 128.tracktionedit");
        file.deleteFile();
        auto edit = te::createEmptyEdit (engine, file);
        tonkori::EngineProfile::applyToEdit (*edit);

        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        const auto made = ss::build (*edit, folder, spec);
        const auto ms = juce::Time::getMillisecondCounterHiRes() - t0;
        const auto seen = ss::count (*edit);
        std::cout << "        made in " << (int) ms << " ms: " << counts (made) << std::endl;
        std::cout << "        counted:  " << counts (seen) << std::endl;

        const int clipsPerTrack = (int) std::ceil (spec.minutes * 60.0 / spec.clipSeconds - 1.0e-9);
        check (seen.audio == 96 && seen.midi == 24 && seen.buses == 8 && seen.channels() == 128 && seen.groups == 8,
               "Stress session: 128 channels (96 audio tracks, 24 MIDI, 8 buses) in 8 groups: " + counts (seen));
        check (seen.filled == 96 && seen.audioClips >= 96 * clipsPerTrack && seen.audioClips <= 96 * (clipsPerTrack + 1)
                   && seen.midiClips >= 24 * 3 && seen.notes >= seen.midiClips * 16,
               "Stress session: every audio track filled with clips back to back from start to end, every MIDI track with clips of notes");
        check (seen.inserts == 96 * 2 + 16 + 24 + 8 && seen.echoes == 16 && seen.sends == 96,
               "Stress session: every audio track has an EQ, a compressor and a send to a bus; 16 have an Echo; each MIDI track an EQ; each bus a reverb or a delay");
        check (seen.automatedTracks == 32 && seen.automationPoints >= 32 * 2 * (int) (spec.minutes * 60.0 / 2.0),
               "Stress session: 32 tracks with fader and pan automation, a point every 2 s");
        check (seen.markers == (int) (spec.minutes * 60.0 / 30.0) && std::abs (seen.seconds - spec.minutes * 60.0) < 0.5,
               "Stress session: a marker every 30 s; as long as asked");
        check (made.materials == 8 && folder.findChildFiles (juce::File::findFiles, false, "*.wav").size() == 8,
               "Stress session: its 8 audio files are written beside it");
        check (made.channels() == seen.channels() && made.audioClips == seen.audioClips && made.sends == seen.sends,
               "Stress session: what it says it made is what the session holds");

        // it plays: 2 s through the master
        const auto out = renderEdit (engine, *edit, dir.getChildFile ("stress-2s.wav"), spec.rate, 2.0);
        bool finite = out.getNumSamples() > 0;
        for (int c = 0; c < out.getNumChannels(); ++c)
            for (int i = 0; i < out.getNumSamples(); ++i) finite = finite && std::isfinite (out.getSample (c, i));
        const float peak = out.getNumSamples() > 0 ? out.getMagnitude (0, out.getNumSamples()) : 0.0f;
        std::cout << "        2 s through the master: peak " << juce::String (juce::Decibels::gainToDecibels (peak, -200.0f), 1) << " dBFS" << std::endl;
        check (finite && peak > 0.01f && peak < 1.0f, "Stress session: plays through the master, finite, heard and under 0 dBFS");

        // it saves and opens again the same
        te::EditFileOperations (*edit).writeToFile (file, false);
        auto again = te::loadEditFromFile (engine, file);
        const auto reopened = again != nullptr ? ss::count (*again) : ss::Made();
        check (again != nullptr && reopened.channels() == seen.channels() && reopened.audioClips == seen.audioClips && reopened.inserts == seen.inserts
                   && reopened.sends == seen.sends && reopened.automationPoints == seen.automationPoints && reopened.markers == seen.markers,
               "Stress session: saved and opened again, the same: " + counts (reopened));
        again = nullptr;
        edit = nullptr;
        tonkori::speed::untilIdle();                            // what the sessions posted runs here, not in the next group
    }
}
