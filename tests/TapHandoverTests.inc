// Included by EngineSelfTest.cpp. Group 226: a meter tap handed to the audio thread is never freed while the audio thread
// is inside it.
//
//   The mixer's meters listen through taps the engine calls on the audio thread (a level measurer's, a fader's before and
//   after). A meter hub cleared its tap, waited 30 ms (50 in the older hub) and freed the tap and its core, trusting the
//   audio thread to have left. The thread sanitizer caught it on the build Mac (Build 80): the desk's hub, closing with
//   the mixer, freed a core the audio thread was still writing. Clearing a tap now waits until no audio thread is inside
//   the old one; then it, and what it feeds, can go.
//
//   The check is exact, not a race left to chance: a tap that holds the "audio thread" inside its call, and the tap
//   cleared meanwhile on another thread. Clearing must not return until that call has left.

namespace taphandovertest
{
    /** A tap whose call waits, inside, until it is let go. */
    struct HoldingTap : te::LevelMeasurer::AudioTap
    {
        std::atomic<bool> inside { false }, letGo { false };
        void hold() noexcept
        {
            inside = true;
            while (! letGo.load()) juce::Thread::sleep (1);
            inside = false;
        }
        void tapAudio (const juce::AudioBuffer<float>&, int, int) noexcept override  { hold(); }
        void tapAudio (const juce::AudioBuffer<double>&, int, int) noexcept override { hold(); }
    };

    /** `enter` calls the tap (as the audio thread does) on a thread of its own; `clear` clears it on another. Returns
        whether clearing waited for the call to leave, and how long it was held there. */
    inline juce::String handOver (std::function<void()> enter, std::function<void()> clear, HoldingTap& tap)
    {
        std::thread audio ([&] { enter(); });
        for (int i = 0; i < 2000 && ! tap.inside.load(); ++i) juce::Thread::sleep (1);
        if (! tap.inside.load()) { tap.letGo = true; audio.join(); return "the tap was never entered"; }

        std::atomic<bool> cleared { false };
        std::thread message ([&] { clear(); cleared = true; });
        juce::Thread::sleep (80);                                      // the "audio thread" is still inside
        const bool returnedWhileInside = cleared.load();
        tap.letGo = true;
        audio.join();
        message.join();
        return returnedWhileInside ? "clearing returned while the audio thread was still inside the tap (it would be freed under it)"
                                   : juce::String();
    }

    inline void tests (te::Engine& engine)
    {
        juce::ignoreUnused (engine);
        juce::StringArray wrong;

        {   // a level measurer's tap (the older meter hub's)
            te::LevelMeasurer m;
            HoldingTap tap;
            m.setAudioTap (&tap);
            juce::AudioBuffer<float> buf (2, 64);
            buf.clear();
            const auto why = handOver ([&] { m.processBuffer (buf, 0, 64); }, [&] { m.setAudioTap (nullptr); }, tap);
            if (why.isNotEmpty()) wrong.add ("level measurer: " + why);
        }

        {   // the hand-over itself, as a fader's taps (the desk's hub) use it
            te::LevelMeasurer::AudioTapSlot slot;
            HoldingTap tap;
            slot.set (&tap);
            juce::AudioBuffer<double> buf (2, 64);
            buf.clear();
            const auto why = handOver ([&] { slot.use ([&] (te::LevelMeasurer::AudioTap& t) { t.tapAudio (buf, 0, 64); }); },
                                       [&] { slot.set (nullptr); }, tap);
            if (why.isNotEmpty()) wrong.add ("fader tap: " + why);
        }

        {   // and the fader's own pre- and post-fader taps are such slots
            using Slot = te::LevelMeasurer::AudioTapSlot;
            static_assert (std::is_same_v<decltype (std::declval<te::VolumeAndPanPlugin&>().preFaderTapSlot()), Slot&>,
                           "the fader's pre-fader tap is handed over through an AudioTapSlot");
            static_assert (std::is_same_v<decltype (std::declval<te::VolumeAndPanPlugin&>().postFaderTapSlot()), Slot&>,
                           "the fader's post-fader tap is handed over through an AudioTapSlot");
        }

        check (wrong.isEmpty(), "Meter taps: clearing one waits until no audio thread is inside it, so it can be freed (a level measurer's, "
                                "and a fader's before and after)" + (wrong.isEmpty() ? juce::String() : ": " + wrong.joinIntoString ("; ")));
    }
}
