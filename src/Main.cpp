#include <JuceHeader.h>
// Single translation unit: the vendored Tracktion example UI defines
// non-inline functions in headers, so everything is compiled here once.
#include "MainComponent.cpp"

//==============================================================================
class TonkoriApplication : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override    { return ProjectInfo::projectName; }
    const juce::String getApplicationVersion() override { return tonkori::build::describe (ProjectInfo::versionString); }
    bool moreThanOneInstanceAllowed() override          { return true; }   // the plug-in scan helper is a second instance

    void initialise (const juce::String& commandLine) override
    {
        // Plug-in scan helper: scan one plug-in, write the result, quit (no window).
        if (commandLine.contains (tonkori::scan::flag))
        {
            tonkori::platform::runAsHelper (false);           // never in the Dock (before the run loop: see MacFiles.h)
            // the raw argument array keeps paths with spaces intact ("FabFilter Pro-Q 3.vst3")
            const int code = tonkori::scan::runChildScan (getCommandLineParameterArray());
            setApplicationReturnValue (code);
            quit();
            return;
        }

        // The stems' network tried on the graphics processor: say what came of it, quit.
        if (commandLine.contains (tonkori::stems::trialFlag))
        {
            tonkori::platform::runAsHelper (false);
            setApplicationReturnValue (tonkori::stems::runTrial (getCommandLineParameterArray()));
            quit();
            return;
        }
        tonkori::stems::trialHelper() = juce::File::getSpecialLocation (juce::File::currentExecutableFile);

        // A plug-in in a process of its own: host it, no window of our own, until the session lets it go.
        if (commandLine.contains ("--" + tonkori::sandbox::uid + ":"))
        {
            tonkori::platform::runAsHelper (true);            // never in the Dock; its plug-in's window can still come to the front
            tonkori::platform::keepAwakeForAudio();                    // no App Nap: a helper has no window most of the time, and its audio must keep time
           #if TONKORI_SANDBOX
            // its plug-in's window closes: Tonkori (this helper's parent) comes back to the front
            tonkori::sandbox::Worker::hostToFront() = [] { tonkori::platform::activateApp ((int) ::getppid()); };
           #endif
            helper = std::make_unique<tonkori::sandbox::Worker>();
            if (! helper->connect (commandLine)) { helper = nullptr; quit(); }
            return;
        }

        tonkori::testing::robotOptions().parse (getCommandLineParameterArray());
        // the loading image (src/ui/Splash.h): up while the main window is built, then it fades
        if (tonkori::ui::splash::shouldShow (tonkori::testing::robotActive()))
        {
            splashWindow = std::make_unique<tonkori::ui::splash::Window> (true, tonkori::ui::splash::versionLine (ProjectInfo::versionString, tonkori::build::number()));
            tonkori::ui::splash::current() = splashWindow.get();
        }
        mainWindow = std::make_unique<MainWindow> (*this);
        if (splashWindow != nullptr)
        {
            splashWindow->onGone = [this] { juce::MessageManager::callAsync ([this] { tonkori::ui::splash::current() = nullptr; splashWindow = nullptr; }); };
            splashWindow->toFront (false);
            splashWindow->finish();
        }
        if (! tonkori::testing::robotActive()) importFromCommandLine (commandLine);
    }

    void anotherInstanceStarted (const juce::String& commandLine) override
    {
        if (! commandLine.contains (tonkori::scan::flag) && ! commandLine.contains (tonkori::stems::trialFlag) && ! commandLine.contains ("--" + tonkori::sandbox::uid + ":")) importFromCommandLine (commandLine);
    }

    void importFromCommandLine (const juce::String& commandLine)
    {
        juce::StringArray files;
        for (auto& a : juce::StringArray::fromTokens (commandLine, true))
        {
            juce::File f (a.unquoted());
            if (a.isNotEmpty() && ! a.startsWith ("-") && f.existsAsFile()) files.add (f.getFullPathName());
        }
        if (files.isEmpty() || mainWindow == nullptr) return;
        if (auto* mc = dynamic_cast<MainComponent*> (mainWindow->getContentComponent()))
        {
            // a session (double-clicked in the Finder) opens; anything else is imported as audio
            for (auto& f : files)
                if (tonkori::session::isSessionFile (juce::File (f))) { mc->openSessionFile (juce::File (f)); return; }
            if (auto* e = mc->getEditForTesting())
                mc->importFiles (files, te::TimePosition(), te::getAudioTracks (*e).getFirst());
        }
    }

    void shutdown() override { tonkori::ui::splash::current() = nullptr; splashWindow = nullptr; mainWindow = nullptr; helper = nullptr; }

    void systemRequestedQuit() override
    {
        // A helper is asked to quit by Command-Q with its plug-in's window in front: that was meant for Tonkori,
        // which is told. The helper leaves when Tonkori lets it go.
        if (helper != nullptr && ! helper->hostGone()) { helper->askHostToQuit(); return; }

        // A long job (export, DDP, conversion) runs its own event loop under a progress window;
        // quitting now would freeze that loop and the app with it. Quit once it has finished
        // or been cancelled.
        if (auto job = runningJob(); job.isNotEmpty())
        {
            if (! quitPending)
                if (auto* mc = mainWindow != nullptr ? dynamic_cast<MainComponent*> (mainWindow->getContentComponent()) : nullptr)
                    mc->flashStatus ("Tonkori DAW will quit when \"" + job + "\" has finished (or Cancel it)");
            quitPending = true;
            juce::Timer::callAfterDelay (250, [this] { systemRequestedQuit(); });
            return;
        }
        quitPending = false;

        if (mainWindow != nullptr)
            if (auto* mc = dynamic_cast<MainComponent*> (mainWindow->getContentComponent()))
                mc->saveCurrentEdit();

        quit();
    }

    /** The title of a progress window that is up (a job running in its own event loop), if any. */
    static juce::String runningJob()
    {
        auto* mcm = juce::ModalComponentManager::getInstance();
        std::function<bool (juce::Component&)> hasProgress = [&] (juce::Component& c)
        {
            if (dynamic_cast<juce::ProgressBar*> (&c) != nullptr) return true;
            for (auto* k : c.getChildren()) if (hasProgress (*k)) return true;
            return false;
        };
        for (int i = 0; i < mcm->getNumModalComponents(); ++i)
            if (auto* m = mcm->getModalComponent (i); m != nullptr && hasProgress (*m))
                return m->getName().isNotEmpty() ? m->getName() : juce::String ("the current job");
        return {};
    }

    bool quitPending = false;

private:
    class MainWindow : public juce::DocumentWindow
    {
    public:
        explicit MainWindow (juce::JUCEApplication& a)
            : DocumentWindow ("Tonkori DAW", juce::Colour (0xff1c1f23), DocumentWindow::allButtons),
              app (a)
        {
            setUsingNativeTitleBar (true);
            setContentOwned (new MainComponent(), true);
            setBackgroundColour (tonkori::ui::colours::bg);
            setResizable (true, false);
            setResizeLimits (900, 500, 10000, 10000);
            centreWithSize (1400, 850);
            setVisible (true);
        }

        void closeButtonPressed() override { app.systemRequestedQuit(); }

    private:
        juce::JUCEApplication& app;
        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MainWindow)
    };

    std::unique_ptr<MainWindow> mainWindow;
    std::unique_ptr<tonkori::ui::splash::Window> splashWindow;   // the loading image, until it has faded
    std::unique_ptr<tonkori::sandbox::Worker> helper;          // when this copy hosts a plug-in for another
};

START_JUCE_APPLICATION (TonkoriApplication)
