#pragma once

#include <JuceHeader.h>

/*  Where a file dialog starts, and the name an export is given (Build 71). The owner, 20 Dec: "File saving should open
    the project folder of the present project. Not to the default Tonkori folder." and "If I change the mix name it
    shouldn't keep the previous name before the export."

    - Every save, open and export dialog starts in the folder of the session that is open (where its .tki is). A
      session never saved starts where the last such dialog was, then in Tonkori's own folders.
    - An export is named after the session as it is called now: its file's name. Save As used to leave the name kept
      inside the session as it was, and exports took that one.
    Tested in group 200. */

namespace tonkori::dialogs
{
    /** The folder a save, open or export dialog starts in. */
    inline juce::File startFolder (const juce::File& sessionFile, const juce::File& lastUsed, const juce::File& fallback)
    {
        if (sessionFile != juce::File() && sessionFile.existsAsFile()) return sessionFile.getParentDirectory();
        if (lastUsed != juce::File() && lastUsed.isDirectory()) return lastUsed;
        return fallback;
    }

    /** What an export is called: the session file's name; the name kept inside the session only when it has no file. */
    inline juce::String exportName (const juce::File& sessionFile, const juce::String& keptName)
    {
        if (sessionFile != juce::File())
            if (const auto f = sessionFile.getFileNameWithoutExtension(); f.isNotEmpty()) return f;
        return keptName.isNotEmpty() ? keptName : juce::String ("Untitled");
    }

    /** The title written into an exported file: the name it was given in the dialog. */
    inline juce::String titleFor (const juce::File& exported) { return exported.getFileNameWithoutExtension(); }
}
