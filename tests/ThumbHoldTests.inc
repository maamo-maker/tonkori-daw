// Build 71, item 6 (group 222): a clip stays drawn while it is trimmed.
//
// The owner: "When trimming a clip the clip itself flashes and disappears." A stretched clip plays a proxy whose
// name carries the clip's length and offset, so each step of a trim names a new file that does not exist yet, and the
// arrangement drew a fresh, empty thumbnail for it. The cause is shown first, then the arrangement's holder
// (src/ui/ThumbHold.h) is held to drawing the last ready waveform, where it was, until the new one is loaded.

#include "../src/ui/ThumbHold.h"

namespace thumbholdtest
{
    namespace th = tonkori::ui::thumbhold;

    /** Stands in for te::SmartThumbnail: loaded or not, as the test says. */
    struct FakeThumb
    {
        juce::File file;
        bool loaded = false;
        bool isFullyLoaded() const noexcept { return loaded; }
        int getNumChannels() const noexcept { return loaded ? 2 : 0; }
    };

    inline void tests (te::Engine& engine, const juce::File& dir)
    {
        const double rate = 48000.0;
        auto src = dir.getChildFile ("thumbhold-src.wav");
        {
            juce::AudioBuffer<float> b (1, (int) (4.0 * rate));
            for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (0, i, 0.2f * (float) std::sin (2.0 * juce::MathConstants<double>::pi * 330.0 * i / rate));
            writeWav (src, b, rate, 24);
        }
        auto edit = te::createEmptyEdit (engine, dir.getChildFile ("thumbhold.tracktionedit"));
        edit->ensureNumberOfAudioTracks (1);
        auto* t = te::getAudioTracks (*edit)[0];

        // the cause: a plain clip keeps its playback file through a trim; a stretched one names a new proxy each step
        auto plain = t->insertWaveClip ("Plain", src, { { 0_tp, te::TimePosition::fromSeconds (3.0) }, {} }, false);
        auto stretched = t->insertWaveClip ("Stretched", src, { { te::TimePosition::fromSeconds (4.0), te::TimePosition::fromSeconds (7.0) }, {} }, false);
        stretched->setPitchChange (2.0f);
        const auto plainBefore = plain->getPlaybackFile().getFile(), stretchedBefore = stretched->getPlaybackFile().getFile();
        plain->setStart (te::TimePosition::fromSeconds (0.5), true, false);
        stretched->setStart (te::TimePosition::fromSeconds (4.5), true, false);
        check (stretched->usesTimeStretchedProxy() && plain->getPlaybackFile().getFile() == plainBefore
               && stretched->getPlaybackFile().getFile() != stretchedBefore,
               "Trim: a stretched clip plays a proxy named by its length and offset: each trim step names a new file (the plain clip's stays)");

        // the holder: the first waveform, then a trim step to a file not made yet: the ready one is drawn, where it was
        th::Holder<FakeThumb> h;
        std::vector<FakeThumb*> made;
        auto make = [&made] (const juce::File& f) { auto p = std::make_unique<FakeThumb>(); p->file = f; made.push_back (p.get()); return p; };
        const te::ClipPosition p0 { { te::TimePosition::fromSeconds (4.0), te::TimePosition::fromSeconds (7.0) }, {} };
        const te::ClipPosition p1 { { te::TimePosition::fromSeconds (4.5), te::TimePosition::fromSeconds (7.0) }, te::TimeDuration::fromSeconds (0.5) };
        const te::ClipPosition p2 { { te::TimePosition::fromSeconds (5.0), te::TimePosition::fromSeconds (7.0) }, te::TimeDuration::fromSeconds (1.0) };
        const juce::File f0 ("/proxy/a.wav"), f1 ("/proxy/b.wav"), f2 ("/proxy/c.wav");

        h.update (f0, p0, make);
        made.back()->loaded = true;
        auto pk = h.pick();
        check (pk.thumb != nullptr && pk.thumb->file == f0 && ! pk.held, "Trim: the clip's own waveform is drawn when it is ready");

        h.update (f1, p1, make);
        pk = h.pick();
        check (pk.thumb != nullptr && pk.thumb->file == f0 && pk.held && pk.position.getStart() == p0.getStart(),
               "Trim: while the new proxy is made, the last ready waveform is drawn, mapped from the position it was made for (it was drawn empty)");

        // a second step before the first is ready: still the last ready one, never an empty one
        h.update (f2, p2, make);
        pk = h.pick();
        check (pk.thumb != nullptr && pk.thumb->file == f0 && pk.held, "Trim: through every step of a trim the last ready waveform stays");

        // the new one loads: it takes over, at the clip's position, and the held one is let go at the next look
        made.back()->loaded = true;
        pk = h.pick();
        check (pk.thumb != nullptr && pk.thumb->file == f2 && ! pk.held && pk.position.getStart() == p2.getStart(),
               "Trim: the new waveform takes over as soon as it is ready");
        h.update (f2, p2, make);
        check (h.previous.thumb == nullptr, "Trim: the held waveform is released once the new one is drawn");

        // a clip moved without trimming keeps its file: its waveform follows it at once, even before it is loaded
        th::Holder<FakeThumb> m;
        m.update (f0, p0, make);
        const te::ClipPosition moved { { te::TimePosition::fromSeconds (6.0), te::TimePosition::fromSeconds (9.0) }, {} };
        m.update (f0, moved, make);
        check (m.pick().position.getStart() == moved.getStart() && made.size() == 4, "Trim: a moved clip's waveform follows it; no new thumbnail is made");
    }
}
