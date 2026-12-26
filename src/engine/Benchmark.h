#pragma once

#include <JuceHeader.h>
#include "StressSession.h"
#include "../safety/Safety.h"
#include "../EngineProfile.h"

/*  The one-click benchmark (Branch 1, the smoothness pass; docs/AUDIT-SPEED.md, section 4.2): Help > Benchmark.

    The offline part (here): the 128-track stress session made in a folder of its own, opened again and 30 s of it
    rendered, each timed by the clock on the wall. The real-time part (the Benchmark window, src/ui/BenchmarkPanel.h)
    then plays it through the sound card for 20 s, silently, measuring the audio blocks and the display's refreshes as
    Window > Performance does. The result is one paragraph to paste, and each run is kept with this Mac's earlier
    ones. */

namespace tonkori::bench
{
    struct Result
    {
        juce::String build, machine, device, when;
        double makeSeconds = 0, openSeconds = 0, renderedSeconds = 0, renderSeconds = 0;
        bool played = false;
        double playedSeconds = 0, meanLoad = 0, worstLoad = 0, deadlineMs = 0;
        int windowsOver = 0, windows = 0, late = 0;
        double refreshesHz = 0, onTime = 0, worstStallMs = 0;
        int channels = 0;
        // the same seconds again with Tonkori LLM answering beside the session (empty: not measured; or why not)
        juce::String llm, llmNote;
        double llmMeanLoad = 0, llmWorstLoad = 0;
        int llmWindowsOver = 0, llmWindows = 0, llmLate = 0;
    };

    inline juce::String machineName()
    {
        return juce::SystemStats::getDeviceDescription().trim().isNotEmpty() ? juce::SystemStats::getDeviceDescription().trim() + ", " + juce::SystemStats::getCpuModel().trim()
                                                                             : juce::SystemStats::getCpuModel().trim();
    }

    inline juce::String paragraph (const Result& r)
    {
        auto s1 = [] (double v) { return juce::String (v, 1); };
        juce::String p;
        p << "Tonkori benchmark, " << r.build << ", " << r.when << ", on " << r.machine << (r.device.isNotEmpty() ? " (" + r.device + ")" : juce::String()) << ".\n";
        p << "The " << r.channels << "-track stress session: made in " << s1 (r.makeSeconds) << " s, opened in " << juce::String (r.openSeconds, 2) << " s; "
          << juce::String (juce::roundToInt (r.renderedSeconds)) << " s rendered in " << s1 (r.renderSeconds) << " s ("
          << s1 (r.renderSeconds > 0.0 ? r.renderedSeconds / r.renderSeconds : 0.0) << " times real time).\n";
        if (! r.played)
            p << "Real time: not played (no sound card is open).";
        else
            p << "Playing it for " << juce::String (juce::roundToInt (r.playedSeconds)) << " s: audio blocks mean " << juce::String (juce::roundToInt (r.meanLoad * 100.0))
              << " %, worst " << juce::String (juce::roundToInt (r.worstLoad * 100.0)) << " % of the " << juce::String (r.deadlineMs, 2) << " ms deadline ("
              << r.windowsOver << " of " << r.windows << " windows over it); late blocks " << r.late << ". Drawing: "
              << juce::String (juce::roundToInt (r.refreshesHz)) << " refreshes a second, " << s1 (r.onTime * 100.0) << " % on time, worst stall "
              << juce::String (juce::roundToInt (r.worstStallMs)) << " ms.";
        if (r.played && r.llm.isNotEmpty())
            p << "\nAgain with " << r.llm << " answering beside it: late blocks " << r.llmLate << " (" << r.late << " without it); audio blocks mean "
              << juce::String (juce::roundToInt (r.llmMeanLoad * 100.0)) << " %, worst " << juce::String (juce::roundToInt (r.llmWorstLoad * 100.0)) << " % of the deadline ("
              << r.llmWindowsOver << " of " << r.llmWindows << " windows over it).";
        else if (r.played && r.llmNote.isNotEmpty())
            p << "\nNot measured with Tonkori LLM answering beside it: " << r.llmNote;
        return p;
    }

    /** Where this Mac's runs are kept. */
    inline juce::File historyFile()
    {
        return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
               #if JUCE_MAC
                .getChildFile ("Application Support")
               #endif
                .getChildFile ("Tonkori DAW").getChildFile ("Benchmarks.json");
    }

    /** The runs kept, newest first (a JSON list of paragraphs). */
    inline juce::StringArray history (const juce::File& f)
    {
        juce::StringArray out;
        const auto json = juce::JSON::parse (f.loadFileAsString());
        if (auto* a = json.getArray())
            for (auto& run : *a)
                if (run.toString().trim().isNotEmpty()) out.add (run.toString().trim());
        return out;
    }

    /** Keeps a run, newest first, the last `keep` of them. */
    inline void remember (const juce::File& f, const juce::String& run, int keep = 20)
    {
        auto runs = history (f);
        runs.insert (0, run.trim());
        while (runs.size() > keep) runs.remove (runs.size() - 1);
        juce::Array<juce::var> list;
        for (auto& r : runs) list.add (r);
        f.getParentDirectory().createDirectory();
        f.replaceWithText (juce::JSON::toString (juce::var (list)) + "\n");
    }

    /** Makes the stress session in `folder`, opens it again and renders `renderSeconds` of it: the offline part. With
        `keep`, the session opened is handed over for the real-time part (one copy in memory, not two). */
    inline Result runOffline (te::Engine& engine, const juce::File& folder, const tonkori::stress::Spec& spec = {}, double renderSeconds = 30.0,
                              std::unique_ptr<te::Edit>* keep = nullptr)
    {
        Result r;
        r.build = "Tonkori DAW " + tonkori::build::describe (ProjectInfo::versionString);
        r.machine = machineName();
        r.when = juce::Time::getCurrentTime().formatted ("%d %b %Y %H:%M");
        folder.deleteRecursively();
        folder.createDirectory();
        const auto file = folder.getChildFile ("Benchmark 128.tracktionedit");
        auto clock = [] { return juce::Time::getMillisecondCounterHiRes() / 1000.0; };

        double t0 = clock();
        {
            auto edit = te::createEmptyEdit (engine, file);
            tonkori::EngineProfile::applyToEdit (*edit);
            r.channels = tonkori::stress::build (*edit, folder.getChildFile ("Audio"), spec).channels();
            te::EditFileOperations (*edit).writeToFile (file, false);
        }
        r.makeSeconds = clock() - t0;

        t0 = clock();
        auto edit = te::loadEditFromFile (engine, file);
        r.openSeconds = clock() - t0;
        if (edit == nullptr) return r;

        const auto out = folder.getChildFile ("Benchmark render.wav");
        te::Renderer::Parameters p (*edit);
        p.tracksToDo = te::toBitSet (te::getAllTracks (*edit));
        p.destFile = out;
        p.audioFormat = engine.getAudioFileFormatManager().getWavFormat();
        p.bitDepth = 32;
        p.sampleRateForAudio = spec.rate;
        p.blockSizeForAudio = 512;
        p.time = { te::TimePosition(), te::TimePosition::fromSeconds (renderSeconds) };
        p.usePlugins = true;
        p.useMasterPlugins = true;
        p.canRenderInMono = false;
        t0 = clock();
        const auto written = te::Renderer::renderToFile ("Benchmark", p);
        r.renderSeconds = clock() - t0;
        r.renderedSeconds = written.existsAsFile() ? renderSeconds : 0.0;
        out.deleteFile();
        if (keep != nullptr) *keep = std::move (edit);
        return r;
    }
}
