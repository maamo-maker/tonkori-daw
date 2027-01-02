#pragma once

#include <JuceHeader.h>

/*  One gate: every connection that leaves this Mac goes through here (docs/PLAN-TONKORI-LLM.md, section 6), and the switch
    called Unplugged closes it.

    What goes through: Claude (Advise and Act), a shared project's repository, the three kinds of model downloads, an instrument's recordings, the library's shelves, web pages opened in the browser, and
    Ableton Link, which speaks to other Macs on the local network; and the audio interface's mixer control, when it is set to
    a mixer on another machine. What does not, because it never leaves the Mac: Tonkori LLM's socket file, and the mixer
    control at its usual address, which is this machine's.

    A new connection opened anywhere else fails group 216, which reads the source. What Tonkori cannot close is what others
    open: a third-party plug-in that checks its licence online does so itself. */

namespace tonkori::net
{
    enum class What { claude, speechModel, stemModel, llmModel, library, catalog, webPage, link, mixer, shared, sounds };

    /** True for an address that is this machine: what is sent there never leaves it. */
    bool isThisMac (const juce::String& address);

    /** The switch. Off until chosen; kept with the settings (tkUnplugged). */
    bool unplugged();
    void setUnplugged (bool, juce::PropertiesFile* keepIn = nullptr);
    void loadSwitch (juce::PropertiesFile&);

    /** Empty when it may go out; otherwise why not, for the person. */
    juce::String whyNot (What);

    /** Opens an address for reading, or gives nothing with `refused` saying why (empty: it was let out and nothing
        answered). What is open when Unplugged is turned on ends there. */
    std::unique_ptr<juce::InputStream> open (What, const juce::URL&, const juce::URL::InputStreamOptions&, juce::String& refused);
    /** Opens a web page in the browser. */
    bool browse (const juce::String& address, juce::String& refused);
    /** For what opens its own connection (Ableton Link's library): asked before it is switched on. */
    bool mayUse (What, juce::String& refused);

    /** "Look now" with Unplugged on: the owner asked for this one request, so it goes out, and the gate is closed again behind it.
        One request of that kind, on this thread, while this lives. */
    struct LetOutOnce
    {
        explicit LetOutOnce (What);
        ~LetOutOnce();
    };

    /** How often the gate was asked, and how often it let something out. */
    struct Counts { int asked = 0, letOut = 0; };
    Counts counts();

    /** What the tests put in the place of the system. */
    struct StandIns
    {
        std::function<std::unique_ptr<juce::InputStream> (const juce::URL&, const juce::URL::InputStreamOptions&)> open;
        std::function<bool (const juce::URL&)> browse;
    };
    void setStandIns (StandIns);
}
