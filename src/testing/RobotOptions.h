#pragma once

#include <JuceHeader.h>

/*  The robot: an automated tester built into the app (off unless launched with --robot).

        Tonkori DAW --robot chaos  [seconds=300] [seed=1] [dir=/path]
        Tonkori DAW --robot filemenu [dir=/path]

    chaos     plays the session on a virtual audio device and performs random real actions for
              the given time: menu commands, plug-ins inserted / removed / moved / opened during
              playback, clips moved, split, deleted across tracks, undo and redo, windows, sessions
              reloaded. Each action is logged before it runs (robot.log), so a crash names it.
    filemenu  runs every File menu command in order, answering its dialogs, and checks what it
              wrote (robot-report.txt; the app's exit code is the number of failures).

    Run it with HOME pointing at a scratch folder: it creates and deletes sessions freely. */

namespace tonkori::testing
{
    struct RobotOptions
    {
        bool active = false;
        juce::String mode = "chaos";
        double seconds = 300.0;
        juce::int64 seed = 1;
        int stepMs = 30;
        juce::File dir;
        juce::String only;                  // only the scripted steps whose name has this in it (to run one again and again)

        void parse (const juce::StringArray& args)
        {
            const int at = args.indexOf ("--robot");
            if (at < 0) return;
            active = true;
            if (at + 1 < args.size() && ! args[at + 1].contains ("=")) mode = args[at + 1];
            for (auto& a : args)
            {
                if (a.startsWith ("seconds=")) seconds = a.fromFirstOccurrenceOf ("=", false, false).getDoubleValue();
                if (a.startsWith ("seed=")) seed = a.fromFirstOccurrenceOf ("=", false, false).getLargeIntValue();
                if (a.startsWith ("step=")) stepMs = a.fromFirstOccurrenceOf ("=", false, false).getIntValue();
                if (a.startsWith ("only=")) only = a.fromFirstOccurrenceOf ("=", false, false);
                if (a.startsWith ("dir=")) dir = juce::File (a.fromFirstOccurrenceOf ("=", false, false));
            }
            if (dir == juce::File()) dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("tonkori-robot");
            dir.createDirectory();
        }
    };

    inline RobotOptions& robotOptions()
    {
        static RobotOptions o;
        return o;
    }

    inline bool robotActive() { return robotOptions().active; }

    /** What MainComponent owns; the robot itself is defined at the end of MainComponent.cpp. */
    struct RobotBase
    {
        virtual ~RobotBase() = default;
    };
}
