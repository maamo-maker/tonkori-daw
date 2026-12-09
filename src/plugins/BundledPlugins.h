#pragma once
// Plug-ins that ship inside Tonkori DAW (Tonkori Notes). On launch they are copied to the
// user's plug-in folders, so Tonkori DAW and every other DAW on the Mac can load them,
// and replaced whenever the app carries a newer build.

#include <JuceHeader.h>
#if JUCE_MAC
 #include <sys/xattr.h>
#endif

namespace tonkori::plugins::bundled
{
    struct Item { juce::String bundleName, folder; };   // folder under ~/Library/Audio/Plug-Ins

    inline std::vector<Item> items()
    {
        return { { "Tonkori Notes.vst3", "VST3" }, { "Tonkori Notes.component", "Components" } };
    }

    inline juce::File bundledDir()
    {
        return juce::File::getSpecialLocation (juce::File::currentApplicationFile)
                   .getChildFile ("Contents/Resources/Plug-Ins");
    }

    inline juce::File userPluginDir (const juce::String& folder)
    {
        return juce::File::getSpecialLocation (juce::File::userHomeDirectory)
                   .getChildFile ("Library/Audio/Plug-Ins").getChildFile (folder);
    }

    /** True when two plug-in bundles hold the same build (same executable and Info.plist). */
    inline bool sameBuild (const juce::File& a, const juce::File& b)
    {
        for (auto rel : { "Contents/Info.plist" })
            if (! a.getChildFile (rel).hasIdenticalContentTo (b.getChildFile (rel))) return false;
        const auto exes = a.getChildFile ("Contents/MacOS").findChildFiles (juce::File::findFiles, false);
        if (exes.isEmpty()) return false;
        for (const auto& f : exes)
            if (! f.hasIdenticalContentTo (b.getChildFile ("Contents/MacOS").getChildFile (f.getFileName()))) return false;
        return true;
    }

   #if JUCE_MAC
    /** A copy from a downloaded app keeps the download's quarantine flag; hosts may then refuse the
        plug-in. These are our own files, copied out of our own app, so the flag is removed. */
    inline void removeQuarantine (const juce::File& f)
    {
        removexattr (f.getFullPathName().toRawUTF8(), "com.apple.quarantine", XATTR_NOFOLLOW);
        if (f.isDirectory())
            for (const auto& c : f.findChildFiles (juce::File::findFilesAndDirectories, true))
                removexattr (c.getFullPathName().toRawUTF8(), "com.apple.quarantine", XATTR_NOFOLLOW);
    }
   #endif

    /** The plug-in folder for every user (where the installer puts Tonkori Notes). */
    inline juce::File systemPluginDir (const juce::String& folder)
    {
        return juce::File ("/Library/Audio/Plug-Ins").getChildFile (folder);
    }

    /** Installs or updates the bundled plug-ins in the user's folders, unless the installer has put the same
        build in the folders for every user: then a copy of the user's own would only be a duplicate for the
        hosts to find, and an earlier one of ours is taken away. Roots are parameters for the self-test.
        Returns the paths that changed. */
    inline juce::StringArray installOrUpdate (const juce::File& src, std::function<juce::File (const juce::String&)> userDir,
                                              std::function<juce::File (const juce::String&)> systemDir)
    {
        juce::StringArray changed;
        if (! src.isDirectory()) return changed;
        for (const auto& it : items())
        {
            const auto from = src.getChildFile (it.folder).getChildFile (it.bundleName);
            if (! from.isDirectory()) continue;
            const auto to = userDir (it.folder).getChildFile (it.bundleName);
            const auto system = systemDir (it.folder).getChildFile (it.bundleName);
            if (system.isDirectory() && sameBuild (from, system))
            {
                if (to.isDirectory() && to.deleteRecursively()) changed.add ("removed " + to.getFullPathName());
                continue;
            }
            if (to.isDirectory() && sameBuild (from, to)) continue;
            to.getParentDirectory().createDirectory();
            to.deleteRecursively();
            if (from.copyDirectoryTo (to))
            {
               #if JUCE_MAC
                removeQuarantine (to);
               #endif
                changed.add (to.getFullPathName());
            }
        }
        return changed;
    }

    inline juce::StringArray installOrUpdate()
    {
       #if JUCE_MAC
        return installOrUpdate (bundledDir(), userPluginDir, systemPluginDir);
       #else
        return {};
       #endif
    }
}
