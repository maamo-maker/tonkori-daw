#pragma once

#include <juce_core/juce_core.h>

/*  Help > User's Manual. The manual (docs/manual) travels in the app as one HTML file that holds its chapters, tables,
    pictures and fonts: docs/manual/tools/pack.py makes it while the app is built. It opens in the browser, beside the
    session, and needs no connection. */
namespace tonkori::help
{
    inline const juce::String manualFileName ("Tonkori DAW Users Manual.html");

    /** Where the manual is read when an app has none inside (a build made without Python). */
    inline const juce::String manualOnline ("https://github.com/maamo-maker/tonkori-daw/tree/main/docs/manual/chapters");

    /** The manual that came with this app: in the Mac's bundle, or beside the program. None if it is in neither. */
    inline juce::File manualFor (const juce::File& app)
    {
        for (auto& f : { app.getChildFile ("Contents/Resources").getChildFile (manualFileName), app.getSiblingFile (manualFileName) })
            if (f.existsAsFile()) return f;
        return {};
    }

    inline juce::File manualFile()  { return manualFor (juce::File::getSpecialLocation (juce::File::currentApplicationFile)); }
}
