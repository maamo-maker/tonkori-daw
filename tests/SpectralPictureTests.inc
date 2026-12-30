// The Spectral Editor's window (group 249). The owner, 30 Dec: "spectral editor doesn t show anything when I open it in the right
// click". The tools were tested; that there was a picture was not. Here the window is made for one clip after another, of every
// kind there is, and its canvas is looked at: there must be a picture in it, or words that say why not.

#include "ui/SpectralWindow.h"

namespace spectralpicturetest
{
    /** Noise at a level, on the channels asked for. */
    static juce::File noise (const juce::File& to, juce::AudioFormat& format, double rate, int channels, std::initializer_list<int> on, double seconds, float level)
    {
        juce::AudioBuffer<float> b (channels, (int) (rate * seconds)); b.clear(); juce::Random r (7);
        for (int c : on) for (int i = 0; i < b.getNumSamples(); ++i) b.setSample (c, i, level * (r.nextFloat() * 2.0f - 1.0f));
        to.deleteFile(); std::unique_ptr<juce::OutputStream> os = to.createOutputStream();
        if (auto w = format.createWriterFor (os, juce::AudioFormatWriterOptions().withSampleRate (rate).withNumChannels (channels).withBitsPerSample (24))) w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
        return to;
    }

    static void tests (te::Engine& engine, const juce::File& root)
    {
        const auto dir = root.getChildFile ("spectral-picture"); dir.createDirectory();
        juce::WavAudioFormat wav; juce::AiffAudioFormat aiff; juce::FlacAudioFormat flac;
        const auto plain = noise (dir.getChildFile ("plain.wav"), wav, 48000, 1, { 0 }, 8.0, 0.1f);
        struct Kind { const char* what; juce::File file; std::function<void (te::AudioClipBase&)> also; double start = 0.0; };
        auto sec = [] (double s) { return te::TimePosition::fromSeconds (s); };
        const std::vector<Kind> kinds {
            { "a mono clip", plain, {} },
            { "a clip ten minutes in", plain, {}, 600.0 },
            { "a stereo clip with sound on the right only", noise (dir.getChildFile ("right.wav"), wav, 48000, 2, { 1 }, 8.0, 0.1f), {} },
            { "a six-channel clip with sound on the fifth only", noise (dir.getChildFile ("six.wav"), wav, 48000, 6, { 4 }, 8.0, 0.1f), {} },
            { "96 kHz", noise (dir.getChildFile ("fast.wav"), wav, 96000, 1, { 0 }, 8.0, 0.1f), {} },
            { "AIFF", noise (dir.getChildFile ("a.aiff"), aiff, 44100, 2, { 0, 1 }, 8.0, 0.1f), {} },
            { "FLAC", noise (dir.getChildFile ("f.flac"), flac, 44100, 2, { 0, 1 }, 8.0, 0.1f), {} },
            { "a quiet clip, at -70 dBFS", noise (dir.getChildFile ("quiet.wav"), wav, 48000, 1, { 0 }, 8.0, 0.0003f), {} },
            { "a trimmed clip", plain, [sec] (te::AudioClipBase& c) { c.setStart (sec (3.0), true, false); } },
            { "a clip at half speed", plain, [] (te::AudioClipBase& c) { c.setSpeedRatio (0.5); } },
            { "a clip at double speed, trimmed", plain, [sec] (te::AudioClipBase& c) { c.setSpeedRatio (2.0); c.setStart (sec (2.0), true, false); } },
            { "a looped clip", plain, [sec] (te::AudioClipBase& c) { c.setLoopRange ({ sec (1.0), sec (3.0) }); } },
            { "a clip that follows a slower session", plain, [] (te::AudioClipBase& c) { c.edit.tempoSequence.getTempo (0)->setBpm (70.0); c.setAutoTempo (true); } },
            { "a clip pulled out past the end of its recording", plain, [sec] (te::AudioClipBase& c) { c.setEnd (sec (20.0), true); } },
            { "a reversed clip", plain, [] (te::AudioClipBase& c) { c.setIsReversed (true); } },
        };
        juce::StringArray blank, said;
        for (auto& k : kinds)
        {
            auto edit = engine64test::newSession (engine, dir, "spectral-picture", 1); auto* t = te::getAudioTracks (*edit)[0];
            auto clip = t->insertWaveClip (k.what, k.file, { { sec (k.start), sec (k.start + 8.0) }, {} }, false);
            if (clip == nullptr) { blank.add (juce::String (k.what) + ": no clip"); continue; }
            if (k.also) k.also (*clip);
            tonkori::ui::SpectralEditorPanel::Hooks h; h.edit = [&] { return edit.get(); }; h.selectedClip = [&]() -> te::AudioClipBase* { return clip.get(); };
            tonkori::ui::SpectralEditorPanel panel (h); double part = 0.0;
            for (const auto until = juce::Time::getMillisecondCounter() + 6000; part < 0.5 && juce::Time::getMillisecondCounter() < until;) { juce::MessageManager::getInstance()->runDispatchLoopUntil (40); part = panel.drawnPart(); }
            if (part < 0.5) blank.add (juce::String (k.what) + " (" + juce::String (juce::roundToInt (100.0 * part)) + " % drawn)"); else said.add (k.what);
        }
        check (blank.isEmpty(), "Spectral Editor: a picture of the sound for every kind of clip (" + juce::String (said.size()) + " of " + juce::String ((int) kinds.size()) + ")" + (blank.isEmpty() ? juce::String() : ": EMPTY for " + blank.joinIntoString ("; ")));

        // ===== the picture is opaque, and of the kind that is the same on every machine. A Mac gives 32 bits where 24 are asked for
        // (juce_CoreGraphicsContext_mac.mm, NativeImageType::create): 24-bit pixels written into that left every one of them see-through,
        // and the window empty, on a Mac and nowhere else (30 Dec: "yes an empty window appears")
        {
            tonkori::ui::SpectralPicture::Ask ask; ask.file = plain; ask.t0 = 1.0; ask.t1 = 3.0; ask.w = 90; ask.h = 60; ask.window = 1; ask.floor = juce::Colour (0xffe8e4dc); ask.mid = juce::Colour (0xff808080); ask.top = juce::Colour (0xff101010);
            juce::AudioFormatManager fm; fm.registerBasicFormats(); tonkori::ui::SpectralPicture::Came came {};
            const auto image = tonkori::ui::SpectralPicture::make (ask, fm, nullptr, came); int clear = 0, dark = 0;
            for (int y = 0; y < image.getHeight(); ++y) for (int x = 0; x < image.getWidth(); ++x) { const auto c = image.getPixelAt (x, y); clear += c.getAlpha() != 255; dark += c.getBrightness() < 0.75f; }
            // drawn over black it is what it is over white: nothing shows through
            double apart = 0.0; juce::Image over[2]; for (int k = 0; k < 2; ++k) { over[k] = juce::Image (juce::Image::ARGB, 90, 60, true); juce::Graphics g (over[k]); g.fillAll (k == 0 ? juce::Colours::black : juce::Colours::white); g.drawImageAt (image, 0, 0); }
            for (int y = 0; y < 60; ++y) for (int x = 0; x < 90; ++x) apart = std::max (apart, (double) std::abs (over[0].getPixelAt (x, y).getBrightness() - over[1].getPixelAt (x, y).getBrightness()));
            check (image.getFormat() == juce::Image::ARGB && clear == 0 && dark > 2700 && apart < 0.01, "Spectral Editor: the picture is opaque and of the kind a Mac gives (" + juce::String (image.getFormat() == juce::Image::ARGB ? "32 bits" : "24 bits asked for, which a Mac does not give") + ", " + juce::String (clear) + " of its pixels see-through, " + juce::String (dark) + " of 5400 with sound in them)");
        }

        // ===== no picture: the window says why, and looks again for a file that comes back
        {
            auto edit = engine64test::newSession (engine, dir, "spectral-words", 1); auto* t = te::getAudioTracks (*edit)[0]; te::AudioClipBase::Ptr clip;
            auto put = [&] (const juce::File& f) { t->deleteRegion ({ te::TimePosition(), sec (100.0) }, nullptr); clip = t->insertWaveClip ("words", f, { { te::TimePosition(), sec (8.0) }, {} }, false); return clip != nullptr; };
            auto words = [&] (std::function<bool (const juce::String&, tonkori::ui::SpectralEditorPanel&)> right, std::function<void()> meanwhile = {}) -> juce::String
            {
                tonkori::ui::SpectralEditorPanel::Hooks h; h.edit = [&] { return edit.get(); }; h.selectedClip = [&]() -> te::AudioClipBase* { return clip.get(); };
                tonkori::ui::SpectralEditorPanel panel (h); panel.addToDesktop (0); panel.setVisible (true); juce::String last;
                for (int pass = 0; pass < (meanwhile ? 2 : 1); ++pass)
                {
                    if (pass == 1) { meanwhile(); right = [] (const juce::String& s, tonkori::ui::SpectralEditorPanel& p) { return s.isEmpty() && p.drawnPart() > 0.5; }; }
                    bool ok = false; for (const auto until = juce::Time::getMillisecondCounter() + 6000; ! ok && juce::Time::getMillisecondCounter() < until;) { juce::MessageManager::getInstance()->runDispatchLoopUntil (40); last = panel.said(); ok = right (last, panel); }
                    if (! ok) return "after " + juce::String (pass) + ": \"" + last + "\"";
                }
                return {};
            };
            const auto silence = noise (dir.getChildFile ("silence.wav"), wav, 48000, 2, {}, 8.0, 0.0f), away = noise (dir.getChildFile ("away.wav"), wav, 48000, 1, { 0 }, 8.0, 0.1f), elsewhere = dir.getChildFile ("elsewhere.bin");
            juce::StringArray wrong; auto expect = [&] (const char* what, const juce::String& r) { if (r.isNotEmpty()) wrong.add (juce::String (what) + " " + r); };
            put (silence); expect ("silence", words ([] (const juce::String& s, tonkori::ui::SpectralEditorPanel&) { return s.contains ("silent"); }));
            put (away); away.moveFileTo (elsewhere); expect ("a file that is away", words ([] (const juce::String& s, tonkori::ui::SpectralEditorPanel&) { return s.contains ("away.wav") && s.contains ("not where"); }, [&] { elsewhere.moveFileTo (away); }));
            put (away); away.replaceWithText ("this is not a sound"); expect ("a broken file", words ([] (const juce::String& s, tonkori::ui::SpectralEditorPanel&) { return s.contains ("away.wav") && s.contains ("could not be read"); }));
            check (wrong.isEmpty(), "Spectral Editor: with no picture it says why (silent, away, not to be read), and a file that comes back is drawn" + (wrong.isEmpty() ? juce::String() : ": " + wrong.joinIntoString ("; ")));

            // two clips selected, the second clicked: that one is shown, until the selection changes
            put (plain); auto other = t->insertWaveClip ("other", plain, { { sec (10.0), sec (18.0) }, {} }, false); te::AudioClipBase* selected = clip.get();
            tonkori::ui::SpectralEditorPanel::Hooks h; h.edit = [&] { return edit.get(); }; h.selectedClip = [&] { return selected; };
            tonkori::ui::SpectralEditorPanel panel (h); panel.addToDesktop (0); panel.setVisible (true);
            auto run = [] { juce::MessageManager::getInstance()->runDispatchLoopUntil (300); };
            run(); const bool one = panel.clip() == clip.get(); panel.showClip (*other); run(); const bool two = panel.clip() == other.get(); selected = other.get(); run(); selected = clip.get(); run(); const bool three = panel.clip() == clip.get();
            check (one && two && three, "Spectral Editor: the clip that was right-clicked is the one shown, and the selection leads again after (" + juce::String ((int) one) + (two ? "1" : "0") + (three ? "1)" : "0)"));
        }
        dir.deleteRecursively();
    }
}
