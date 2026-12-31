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

    /** Its colours (30 Dec: "add in the comparisonics colours for the spectral editor"): each region of pitch in the colour it has on
        the waveforms (View > Waveform Colours > Frequency colours), loudness in how strongly it stands out, on dark and on light. */
    static void colourTests (te::Engine& engine, const juce::File& root)
    {
        namespace ui = tonkori::ui; namespace waves = tonkori::ui::spectral; namespace spec = tonkori::spectral;
        const auto dir = root.getChildFile ("spectral-colours"); dir.createDirectory(); juce::WavAudioFormat wav;
        const double rate = 48000.0, tau = juce::MathConstants<double>::twoPi; const auto& e = waves::bandEdges(); constexpr int regions = waves::numBands;
        std::array<double, regions> tone {}; for (int b = 0; b < regions; ++b) tone[(size_t) b] = std::sqrt (e[(size_t) b] * e[(size_t) b + 1]);
        auto write = [&] (const juce::String& name, const std::vector<std::pair<double, double>>& tones)      // (hertz, dBFS), a second each
        {
            juce::AudioBuffer<float> b (1, (int) (rate * (double) tones.size()));
            for (int i = 0; i < b.getNumSamples(); ++i) { const auto& [hz, dB] = tones[(size_t) (i / (int) rate)]; b.setSample (0, i, (float) (std::pow (10.0, dB / 20.0) * std::sin (tau * hz * i / rate))); }
            const auto f = dir.getChildFile (name); f.deleteFile(); std::unique_ptr<juce::OutputStream> os = f.createOutputStream();
            if (auto w = wav.createWriterFor (os, juce::AudioFormatWriterOptions().withSampleRate (rate).withNumChannels (1).withBitsPerSample (24))) w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
            return f;
        };
        juce::AudioFormatManager fm; fm.registerBasicFormats(); const juce::Colour grounds[] { juce::Colour (0xff15171b), juce::Colour (0xffece7dc) };
        auto picture = [&] (const juce::File& f, double seconds, juce::Colour floor, bool hues, int w = 160, int h = 300)
        {
            ui::SpectralPicture::Ask ask; ask.file = f; ask.t0 = 0.0; ask.t1 = seconds; ask.low = 20.0; ask.high = 20000.0; ask.w = w; ask.h = h; ask.window = 2; ask.hues = hues;
            ask.floor = floor; ask.mid = juce::Colour (0xff808080); ask.top = floor.getBrightness() < 0.5f ? juce::Colour (0xfff0f0f0) : juce::Colour (0xff101010);
            ui::SpectralPicture::Came came {}; return ui::SpectralPicture::make (ask, fm, nullptr, came);
        };
        /** In the middle of the n-th tone: what stands out most from the ground, and its row. */
        auto brightest = [&] (const juce::Image& im, int n, int of, juce::Colour floor) { const int x = (2 * n + 1) * im.getWidth() / (2 * of); int at = 0; double most = 0.0; for (int y = 0; y < im.getHeight(); ++y) if (const double c = ui::contrastRatio (im.getPixelAt (x, y), floor); c > most) { most = c; at = y; } return std::tuple { im.getPixelAt (x, at), at, most }; };
        auto turn = [] (juce::Colour a, juce::Colour b) { const float d = std::abs (a.getHue() - b.getHue()); return juce::jmin (d, 1.0f - d); };

        // ===== the same sound, the same colour as on the waveforms
        {
            std::vector<std::pair<double, double>> tones; for (double hz : tone) tones.push_back ({ hz, -20.0 }); const auto f = write ("regions.wav", tones);
            waves::Analysis seen; { std::unique_ptr<juce::AudioFormatReader> in (fm.createReaderFor (f)); waves::analyse (*in, seen, {}); seen.complete = true; }
            juce::StringArray wrong; double furthest = 0.0;
            for (auto ground : grounds)
            {
                const auto im = picture (f, regions, ground, true); if (! im.isValid()) { wrong.add ("no picture"); break; }
                for (int b = 0; b < regions; ++b)
                {
                    const auto [c, y, most] = brightest (im, b, regions, ground); const auto* seg = seen.at (b + 0.5); const auto wave = seg != nullptr ? waves::colourFor (*seg, waves::Mode::comparisonics) : juce::Colour();
                    const double row = 20000.0 * std::pow (20.0 / 20000.0, (y + 0.5) / im.getHeight()); const auto what = juce::String (juce::roundToInt (tone[(size_t) b])) + " Hz" + (ground.getBrightness() < 0.5f ? "" : " on paper") + " " + c.toDisplayString (false) + ", the waveform " + wave.toDisplayString (false);
                    if (std::abs (std::log2 (row / tone[(size_t) b])) > 0.2) wrong.add (what + ": at " + juce::String (juce::roundToInt (row)) + " Hz");
                    if (b == regions - 1) { if (c.getSaturation() > 0.2f) wrong.add (what + ": air has a colour"); }
                    else { furthest = std::max (furthest, (double) turn (c, wave)); if (turn (c, wave) > 0.035f || c.getSaturation() < 0.4f) wrong.add (what); }
                    if (most < 4.5) wrong.add (what + ": only " + juce::String (most, 1) + ":1 from the ground");
                }
            }
            check (wrong.isEmpty(), "Spectral Editor: each region of pitch in the colour it has on the waveforms, on a dark ground and on a light one (the furthest hue " + juce::String (360.0 * furthest, 1) + " degrees off)" + (wrong.isEmpty() ? juce::String() : ": " + wrong.joinIntoString ("; ")));
        }

        // ===== the louder, the further from the ground, in every region
        {
            juce::StringArray wrong;
            for (int b = 0; b < regions; ++b)
            {
                std::vector<std::pair<double, double>> tones; for (double dB : { -80.0, -60.0, -40.0, -20.0 }) tones.push_back ({ tone[(size_t) b], dB }); const auto f = write ("levels-" + juce::String (b) + ".wav", tones);
                for (auto ground : grounds) { const auto im = picture (f, 4.0, ground, true); double last = 1.0; juce::String row; bool ok = im.isValid(); for (int n = 0; ok && n < 4; ++n) { const double c = std::get<2> (brightest (im, n, 4, ground)); row << juce::String (c, 2) << " "; ok = c > last * 1.12; last = c; } if (! ok) wrong.add (juce::String (juce::roundToInt (tone[(size_t) b])) + " Hz: " + row); }
            }
            check (wrong.isEmpty(), "Spectral Editor: in its colours too, a louder sound stands out more, from -80 to -20 dBFS in all eight regions" + (wrong.isEmpty() ? juce::String() : ": " + wrong.joinIntoString ("; ")));
        }

        // ===== switched off, the picture is what it was: the scheme's own three colours and what lies between them. And opaque either way
        {
            const auto f = noise (dir.getChildFile ("noise.wav"), wav, rate, 1, { 0 }, 4.0, 0.1f); int coloured[2] {}, clear = 0;
            for (int on = 0; on < 2; ++on) { const auto im = picture (f, 4.0, juce::Colour (0xff202020), on == 1); for (int y = 0; y < im.getHeight(); ++y) for (int x = 0; x < im.getWidth(); ++x) { const auto c = im.getPixelAt (x, y); clear += c.getAlpha() != 255; coloured[on] += c.getSaturation() > 0.1f; } }
            check (coloured[0] == 0 && coloured[1] > 160 * 300 / 2 && clear == 0, "Spectral Editor: plain, no pixel has a hue of its own; in colours most have (" + juce::String (coloured[0]) + " and " + juce::String (coloured[1]) + " of 48000), and none is see-through");
        }

        // ===== the window: in colours when it is first opened; the button takes them off and puts them back; the next window is as it was left
        {
            const auto was = ui::colours::schemeName; auto edit = engine64test::newSession (engine, dir, "spectral-colours", 1); auto* t = te::getAudioTracks (*edit)[0]; const auto f = noise (dir.getChildFile ("clip.wav"), wav, rate, 1, { 0 }, 8.0, 0.15f);
            auto clip = t->insertWaveClip ("colours", f, { { te::TimePosition(), te::TimePosition::fromSeconds (8.0) }, {} }, false); std::optional<bool> kept; juce::StringArray wrong, cut, faint, covered, crossed; int words = 0;
            ui::SpectralEditorPanel::Hooks h; h.edit = [&] { return edit.get(); }; h.selectedClip = [&]() -> te::AudioClipBase* { return clip.get(); }; h.inColours = [&] { return kept.value_or (true); }; h.keepColours = [&] (bool on) { kept = on; };
            // (how much of the canvas has a hue)
            auto hued = [] (ui::SpectralEditorPanel& p) { const auto shot = p.createComponentSnapshot (p.canvas(), false, 1.0f); int some = 0, all = 0; for (int y = 3; y < shot.getHeight() - 3; y += 4) for (int x = 3; x < shot.getWidth() - 3; x += 4) { ++all; some += shot.getPixelAt (x, y).getSaturation() > 0.35f; } return all > 0 ? (double) some / all : 0.0; };
            auto until = [&] (ui::SpectralEditorPanel& p, std::function<bool (double)> right) { double v = 0.0; for (const auto end = juce::Time::getMillisecondCounter() + 8000; juce::Time::getMillisecondCounter() < end;) { juce::MessageManager::getInstance()->runDispatchLoopUntil (60); v = hued (p); if (right (v) && p.drawnPart() > 0.5) break; } return v; };
            spec::Region box; box.t0 = 1.0; box.t1 = 3.0; box.f0 = 1200.0; box.f1 = 6000.0; box.gainDb = -24.0; spec::add (*clip, box, nullptr); box.t0 = 4.0; box.t1 = 5.5; box.f0 = 60.0; box.f1 = 300.0; box.heal = true; spec::add (*clip, box, nullptr);
            for (auto* scheme : { "Paper", "Ink" })
            {
                if (auto* q = ui::findPalette (scheme)) ui::applyPalette (*q);
                ui::LookAndFeel laf; juce::LookAndFeel::setDefaultLookAndFeel (&laf); kept.reset();
                {
                    ui::SpectralEditorPanel panel (h); panel.addToDesktop (0); panel.setVisible (true);
                    if (const double v = until (panel, [] (double x) { return x > 0.4; }); v <= 0.4 || ! panel.colourButton().getToggleState()) wrong.add (juce::String (scheme) + ": opened with " + juce::String (juce::roundToInt (100.0 * v)) + " % in colour");
                    // the key beside the scale: the colour of each pitch, where the picture has that pitch
                    for (double hz : { 100.0, 250.0, 630.0, 1600.0, 4000.0 }) { const auto shot = panel.createComponentSnapshot (panel.getLocalBounds(), false, 1.0f); const auto at = panel.placeOf (0.0, hz).toInt(); const auto c = shot.getPixelAt (panel.canvas().getX() - 2, at.y), want = waves::colourOfPitch (hz); if (turn (c, want) > 0.05f || c.getSaturation() < 0.35f) wrong.add (juce::String (scheme) + ": the key at " + juce::String (hz) + " Hz is " + c.toDisplayString (false) + ", not " + want.toDisplayString (false)); }
                    everyplugintest::readWords (panel, juce::String ("Spectral Editor in ") + scheme, cut, faint, covered, crossed, words);
                    panel.colourButton().triggerClick(); if (const double v = until (panel, [] (double x) { return x < 0.1; }); v >= 0.1 || kept != std::optional<bool> (false)) wrong.add (juce::String (scheme) + ": switched off, " + juce::String (juce::roundToInt (100.0 * v)) + " % in colour");
                    everyplugintest::readWords (panel, juce::String ("Spectral Editor, plain, in ") + scheme, cut, faint, covered, crossed, words);
                }
                {
                    ui::SpectralEditorPanel panel (h); panel.addToDesktop (0); panel.setVisible (true); if (const double v = until (panel, [] (double x) { return x < 0.1; }); v >= 0.1 || panel.colourButton().getToggleState()) wrong.add (juce::String (scheme) + ": the next window forgot");
                    panel.colourButton().triggerClick(); if (const double v = until (panel, [] (double x) { return x > 0.4; }); v <= 0.4 || kept != std::optional<bool> (true)) wrong.add (juce::String (scheme) + ": switched on again, " + juce::String (juce::roundToInt (100.0 * v)) + " % in colour");
                }
                juce::LookAndFeel::setDefaultLookAndFeel (nullptr);
            }
            if (auto* q = ui::findPalette (was)) ui::applyPalette (*q);
            check (wrong.isEmpty(), "Spectral Editor: opens in colours, with their key beside the scale; Colours takes them off and puts them back, and is remembered" + (wrong.isEmpty() ? juce::String() : ": " + wrong.joinIntoString ("; ")));
            check (cut.isEmpty() && faint.isEmpty() && covered.isEmpty() && crossed.isEmpty(), "Spectral Editor: every word in it can be read, in colours and plain, in Paper and in Ink (" + juce::String (words) + " words)" + (cut.isEmpty() ? "" : "; cut: " + cut.joinIntoString (", ")) + (faint.isEmpty() ? "" : "; faint: " + faint.joinIntoString (", ")) + (covered.isEmpty() ? "" : "; covered: " + covered.joinIntoString (", ")) + (crossed.isEmpty() ? "" : "; crossed: " + crossed.joinIntoString (", ")));
        }
        dir.deleteRecursively();
    }
}
