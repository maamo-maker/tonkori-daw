// Included by EngineSelfTest.cpp. Group 227: a job's progress reaches its window on the message thread only.
//
//   An export, a freeze or an import runs on a worker behind a progress window, and reported its progress by calling
//   JUCE's ThreadWithProgressWindow::setProgress from that worker. setProgress writes a plain double the window's
//   progress bar reads on the message thread: a data race (the thread sanitizer, Build 80: 56 of its 77 reports). The
//   worker now stores into an atomic, and a timer on the message thread hands it to the window.

namespace progressrelaytest
{
    inline void tests()
    {
        std::atomic<int> offThread { 0 }, onThread { 0 };
        std::atomic<double> last { -1.0 };
        {
            tonkori::ProgressRelay relay ([&] (double p)
            {
                (juce::MessageManager::getInstance()->isThisTheMessageThread() ? onThread : offThread)++;
                last = p;
            });
            std::thread worker ([&] { for (int i = 0; i <= 100; ++i) { relay.report (i / 100.0); juce::Thread::sleep (1); } });
            const auto until = juce::Time::getMillisecondCounter() + 600;
            while (juce::Time::getMillisecondCounter() < until)
                juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
            worker.join();
            juce::MessageManager::getInstance()->runDispatchLoopUntil (100);
        }
        check (offThread.load() == 0 && onThread.load() > 0 && std::abs (last.load() - 1.0) < 1.0e-9,
               "Progress windows: a job's progress reaches its window on the message thread only (" + juce::String (onThread.load())
                   + " updates there, " + juce::String (offThread.load()) + " from the worker; the last " + juce::String (last.load(), 2) + ")");
    }
}
