#pragma once

#include <juce_core/juce_core.h>

/*  Help > User's Manual. The manual (docs/manual) travels in the app as one HTML file that holds its chapters, tables,
    pictures and fonts: docs/manual/tools/pack.py makes it while the app is built. It opens in the browser, beside the
    session, and needs no connection.

    Help > Plug-ins Booklet. What each of Tonkori's plug-ins is best for, in pictures: one PDF (docs/booklet) that the
    build copies to the same place. It opens in the Mac's own reader. */
namespace tonkori::help
{
    inline const juce::String manualFileName ("Tonkori DAW Users Manual.html");

    /** Where the manual is read when an app has none inside (a build made without Python). */
    inline const juce::String manualOnline ("https://github.com/maamo-maker/tonkori-daw/tree/main/docs/manual/chapters");

    inline const juce::String bookletFileName ("Tonkori Plug-ins Booklet.pdf");
    inline const juce::String bookletOnline ("https://github.com/maamo-maker/tonkori-daw/tree/main/docs/booklet");

    /** A file that came with this app: in the Mac's bundle, or beside the program. None if it is in neither. */
    inline juce::File cameWith (const juce::File& app, const juce::String& name)
    {
        for (auto& f : { app.getChildFile ("Contents/Resources").getChildFile (name), app.getSiblingFile (name) })
            if (f.existsAsFile()) return f;
        return {};
    }

    inline juce::File manualFor (const juce::File& app)   { return cameWith (app, manualFileName); }
    inline juce::File bookletFor (const juce::File& app)  { return cameWith (app, bookletFileName); }

    inline juce::File manualFile()   { return manualFor (juce::File::getSpecialLocation (juce::File::currentApplicationFile)); }
    inline juce::File bookletFile()  { return bookletFor (juce::File::getSpecialLocation (juce::File::currentApplicationFile)); }
}
