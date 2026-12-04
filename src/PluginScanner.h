#pragma once

#include <JuceHeader.h>

/*  Out-of-process plug-in scanning (as Logic, Live and Reaper do).

    Each AU/VST3 is opened by a separate copy of Tonkori started with
    "--tonkori-scan <format> <identifier> <result.xml>". A plug-in that crashes or hangs
    while being scanned only takes that helper down; it is skipped (blacklisted) and the
    scan carries on, so one bad plug-in can never crash the session. */

namespace tonkori::scan
{
    inline const char* flag = "--tonkori-scan";

    /** Child side: scans one plug-in and writes its descriptions. Returns the exit code. */
    inline int runChildScan (const juce::StringArray& args)
    {
        const int i = args.indexOf (flag);
        if (i < 0 || i + 3 >= args.size()) return 2;
        const auto formatName = args[i + 1], identifier = args[i + 2];
        const juce::File out (args[i + 3]);

        juce::AudioPluginFormatManager fm;
        juce::addDefaultFormatsToManager (fm);

        juce::OwnedArray<juce::PluginDescription> found;
        for (auto* f : fm.getFormats())
            if (f->getName() == formatName)
                f->findAllTypesForFile (found, identifier);

        // Validate, as Logic's auval does: open each plug-in, prepare it and run one block.
        // A plug-in that crashes or hangs here takes only this helper down, and the host marks
        // it as failed, instead of crashing a session later when it is inserted.
        // Shells holding many plug-ins (Waves) are validated on their first few entries.
        int validated = 0;
        for (auto* d : found)
        {
            if (validated++ >= 8) break;
            juce::String error;
            auto instance = fm.createPluginInstance (*d, 48000.0, 512, error);
            if (instance == nullptr) return 4;
            instance->enableAllBuses();
            instance->prepareToPlay (48000.0, 512);
            juce::AudioBuffer<float> buffer (juce::jmax (2, instance->getTotalNumInputChannels(), instance->getTotalNumOutputChannels()), 512);
            buffer.clear();
            juce::MidiBuffer midi;
            instance->processBlock (buffer, midi);
            instance->releaseResources();
        }

        juce::XmlElement xml ("PLUGINS");
        for (auto* d : found)
            xml.addChildElement (d->createXml().release());
        return xml.writeTo (out) ? 0 : 3;
    }

    class OutOfProcessScanner : public juce::KnownPluginList::CustomScanner
    {
    public:
        bool findPluginTypesFor (juce::AudioPluginFormat& format, juce::OwnedArray<juce::PluginDescription>& result,
                                 const juce::String& fileOrIdentifier) override
        {
            const auto exe = juce::File::getSpecialLocation (juce::File::currentExecutableFile);
            // One result file per helper: scans run in parallel, so the name must be unique
            // before the helper creates it (getNonexistentChildFile alone would race).
            static std::atomic<int> counter { 0 };
            const auto out = juce::File::getSpecialLocation (juce::File::tempDirectory)
                                .getChildFile ("tonkori-scan-" + juce::String (juce::Time::currentTimeMillis()) + "-"
                                               + juce::String (++counter) + "-" + juce::String (juce::Random::getSystemRandom().nextInt()) + ".xml");

            juce::ChildProcess child;
            if (! child.start (juce::StringArray { exe.getFullPathName(), flag, format.getName(), fileOrIdentifier, out.getFullPathName() }, 0))
                return false;

            // Up to 2 minutes per plug-in (some AUs authorise or build caches on first open);
            // shells that hold hundreds of plug-ins (Waves) get 10 minutes.
            int limitMs = fileOrIdentifier.containsIgnoreCase ("WaveShell") ? 600000 : 120000;
            if (auto t = juce::SystemStats::getEnvironmentVariable ("TONKORI_SCAN_TIMEOUT_MS", {}).getIntValue(); t > 0) limitMs = t;   // tests
            for (int waited = 0; child.isRunning() && waited < limitMs; waited += 100)
            {
                if (shouldExit()) { child.kill(); out.deleteFile(); return true; }
                juce::Thread::sleep (100);
            }

            if (child.isRunning()) { child.kill(); out.deleteFile(); return false; }   // hung: skip it

            // A helper killed by a crash may still report exit code 0, so success also needs
            // the result file, which is written only after validation passed.
            const bool clean = child.getExitCode() == 0 && out.existsAsFile();

            if (auto xml = juce::parseXML (out))
                for (auto* e : xml->getChildIterator())
                {
                    auto d = std::make_unique<juce::PluginDescription>();
                    if (d->loadFromXml (*e)) result.add (d.release());
                }
            out.deleteFile();
            return clean;
        }
    };
}
